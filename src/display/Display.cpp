
#include "Display.h"
#include <cstring>

namespace
{
    // Выводы программного I2C, задаются в Display::begin()
    Pin sdaPin = {};
    Pin sclPin = {};

    // GPIO и задержки для U8g2
    uint8_t STM32_GPIO_Delay(
        u8x8_t* u8x8,
        uint8_t message,
        uint8_t argument,
        void* data
    )
    {
        (void)u8x8;
        (void)data;

        switch (message)
        {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            sdaPin.configure(GPIO_MODE_OUTPUT_OD);
            sclPin.configure(GPIO_MODE_OUTPUT_OD);
            sdaPin.write(true);
            sclPin.write(true);
            break;

        case U8X8_MSG_GPIO_I2C_CLOCK:
            sclPin.write(argument);
            break;

        case U8X8_MSG_GPIO_I2C_DATA:
            sdaPin.write(argument);
            break;

        case U8X8_MSG_DELAY_MILLI:
            HAL_Delay(argument);
            break;

        case U8X8_MSG_DELAY_10MICRO:
        {
            for (volatile uint32_t i = 0;
                i < argument * 100U;
                i++)
            {
                __NOP();
            }
            break;
        }

        case U8X8_MSG_DELAY_100NANO:
            __NOP();
            break;

        case U8X8_MSG_DELAY_NANO:
            __NOP();
            break;

        case U8X8_MSG_DELAY_I2C:
        {
            // Задержка для программного I2C после перехода на 160 МГц.
            // 1–2: около 5 мкс, 4: около 2 мкс.
            uint32_t loops = (argument <= 2) ? 50U : 20U;

            for (volatile uint32_t i = 0;
                i < loops;
                i++)
            {
                __NOP();
            }
            break;
        }

        default:
            break;
        }

        return 1;
    }
}

Display::Display()
    : initialized(false)
{
    std::memset(&u8g2, 0, sizeof(u8g2));
}

bool Display::begin(const Pin& sda, const Pin& scl)
{
    sdaPin = sda;
    sclPin = scl;

    // SH1106, 128x64, полный буфер,
    // программный I2C.
    u8g2_Setup_sh1106_i2c_128x64_noname_f(
        &u8g2,
        U8G2_R0,
        u8x8_byte_sw_i2c,
        STM32_GPIO_Delay
    );

    // Адрес дисплея 0x3C (формат U8g2: 8 бит).
    u8g2_SetI2CAddress(&u8g2, 0x3C << 1);

    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);

    u8g2_SetFont(&u8g2, u8g2_font_6x12_tf);

    initialized = true;

    clear();
    return true;
}

void Display::clear()
{
    if (!initialized)
        return;

    u8g2_ClearBuffer(&u8g2);
}

void Display::send()
{
    if (!initialized)
        return;

    pending = false;
    again = false;
    u8g2_SendBuffer(&u8g2);
}

void Display::requestSend()
{
    if (!initialized)
        return;

    if (pending)
    {
        again = true;   // перерисуем после текущей отправки
    }
    else
    {
        pending = true;
        nextRow = 0;
    }
}

void Display::step()
{
    if (!pending)
        return;

    // Одна строка тайлов: 16 тайлов по 8 байт
    u8x8_DrawTile(u8g2_GetU8x8(&u8g2), 0, nextRow, 16,
        u8g2_GetBufferPtr(&u8g2) + nextRow * 128);

    if (++nextRow >= 8)
    {
        pending = again;
        again = false;
        nextRow = 0;
    }
}

void Display::setFont(const uint8_t* font)
{
    if (!initialized || font == nullptr)
        return;

    u8g2_SetFont(&u8g2, font);
}

void Display::drawText(int x, int y, const char* text)
{
    if (!initialized || text == nullptr)
        return;

    u8g2_DrawStr(&u8g2, x, y, text);
}

void Display::drawTextCentered(int y, const char* text)
{
    if (!initialized || text == nullptr)
        return;

    int width = u8g2_GetStrWidth(&u8g2, text);
    int x = (WIDTH - width) / 2;

    drawText(x, y, text);
}

void Display::drawFrame(
    int x,
    int y,
    int width,
    int height
)
{
    if (!initialized)
        return;

    u8g2_DrawFrame(
        &u8g2,
        x,
        y,
        width,
        height
    );
}

void Display::drawBox(
    int x,
    int y,
    int width,
    int height
)
{
    if (!initialized)
        return;

    u8g2_DrawBox(
        &u8g2,
        x,
        y,
        width,
        height
    );
}

void Display::drawLine(
    int x1,
    int y1,
    int x2,
    int y2
)
{
    if (!initialized)
        return;

    u8g2_DrawLine(
        &u8g2,
        x1,
        y1,
        x2,
        y2
    );
}

void Display::drawProgressBar(
    int x,
    int y,
    int width,
    int height,
    int value
)
{
    if (!initialized)
        return;

    if (value < 0) value = 0;
    if (value > 100) value = 100;

    u8g2_DrawFrame(
        &u8g2,
        x,
        y,
        width,
        height
    );

    int fillWidth = (width - 2) * value / 100;

    if (fillWidth > 0)
    {
        u8g2_DrawBox(
            &u8g2,
            x + 1,
            y + 1,
            fillWidth,
            height - 2
        );
    }
}

void Display::showMessage(
    const char* title,
    const char* message
)
{
    if (!initialized)
        return;

    clear();

    u8g2_SetFont(&u8g2, u8g2_font_6x12_tf);

    drawTextCentered(15, title);

    drawLine(0, 21, WIDTH - 1, 21);

    drawTextCentered(42, message);

    send();
}
