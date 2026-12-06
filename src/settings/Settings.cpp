#include "Settings.h"

namespace
{
    constexpr uint32_t PAGE_ADDRESS = 0x081FE000UL;   // банк 2, страница 127
    constexpr uint32_t PAGE_NUMBER = 127;
    constexpr uint32_t MAGIC = 0x4C524131UL;

    constexpr uint32_t ERROR_FLAGS =
        FLASH_NSSR_EOP | FLASH_NSSR_OPERR | FLASH_NSSR_PROGERR |
        FLASH_NSSR_WRPERR | FLASH_NSSR_PGAERR | FLASH_NSSR_SIZERR |
        FLASH_NSSR_PGSERR;

    bool waitReady()
    {
        const uint32_t start = HAL_GetTick();

        while (FLASH->NSSR & FLASH_NSSR_BSY)
        {
            if (HAL_GetTick() - start > 500)
            {
                return false;
            }
        }

        return true;
    }
}

uint32_t SettingsStore::checksum(const Record& record)
{
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&record);
    uint32_t hash = 2166136261u;   // FNV-1a по первым 12 байтам

    for (uint32_t i = 0; i < 12; i++)
    {
        hash = (hash ^ bytes[i]) * 16777619u;
    }

    return hash;
}

bool SettingsStore::load()
{
    const Record* record = reinterpret_cast<const Record*>(PAGE_ADDRESS);

    Record copy = *record;

    if (copy.magic != MAGIC || copy.check != checksum(copy) ||
        copy.channel >= Settings::CHANNEL_COUNT ||
        copy.range >= Settings::RANGE_COUNT ||
        copy.powerDbm < 2 || copy.powerDbm > 17)
    {
        value = Settings();
        return false;
    }

    value.myId = copy.myId;
    value.peerId = copy.peerId;
    value.channel = copy.channel;
    value.powerDbm = copy.powerDbm;
    value.range = copy.range;
    return true;
}

bool SettingsStore::save()
{
    // Адрес рассчитан на 2 МБ Flash с двумя банками
    if (*reinterpret_cast<const uint16_t*>(FLASHSIZE_BASE) != 2048)
    {
        return false;
    }

    Record record = {};
    record.magic = MAGIC;
    record.myId = value.myId;
    record.peerId = value.peerId;
    record.channel = value.channel;
    record.powerDbm = value.powerDbm;
    record.range = value.range;
    record.check = checksum(record);

    __HAL_RCC_FLASH_CLK_ENABLE();

    if (!waitReady())
    {
        return false;
    }

    if (FLASH->NSCR & FLASH_NSCR_LOCK)
    {
        FLASH->NSKEYR = 0x45670123UL;
        FLASH->NSKEYR = 0xCDEF89ABUL;
    }

    bool ok = !(FLASH->NSCR & FLASH_NSCR_LOCK);

    if (ok)
    {
        FLASH->NSSR = ERROR_FLAGS;

        // Стирание страницы
        MODIFY_REG(FLASH->NSCR, FLASH_NSCR_PNB | FLASH_NSCR_BKER,
            FLASH_NSCR_PER | FLASH_NSCR_BKER |
            (PAGE_NUMBER << FLASH_NSCR_PNB_Pos));
        SET_BIT(FLASH->NSCR, FLASH_NSCR_STRT);
        ok = waitReady();
        CLEAR_BIT(FLASH->NSCR, FLASH_NSCR_PER);
        ok = ok && !(FLASH->NSSR & (ERROR_FLAGS & ~FLASH_NSSR_EOP));
        FLASH->NSSR = ERROR_FLAGS;
    }

    if (ok)
    {
        // Запись одним 128-битным словом
        const uint32_t* words = reinterpret_cast<const uint32_t*>(&record);
        volatile uint32_t* target =
            reinterpret_cast<volatile uint32_t*>(PAGE_ADDRESS);

        SET_BIT(FLASH->NSCR, FLASH_NSCR_PG);
        __disable_irq();
        for (int i = 0; i < 4; i++)
        {
            target[i] = words[i];
        }
        __DSB();
        __enable_irq();

        ok = waitReady();
        CLEAR_BIT(FLASH->NSCR, FLASH_NSCR_PG);
        ok = ok && !(FLASH->NSSR & (ERROR_FLAGS & ~FLASH_NSSR_EOP));
        FLASH->NSSR = ERROR_FLAGS;
    }

    SET_BIT(FLASH->NSCR, FLASH_NSCR_LOCK);

    if (!ok)
    {
        return false;
    }

    // Проверка чтением
    SettingsStore check;
    return check.load() && check.value.myId == value.myId &&
        check.value.peerId == value.peerId &&
        check.value.channel == value.channel &&
        check.value.powerDbm == value.powerDbm &&
        check.value.range == value.range;
}
