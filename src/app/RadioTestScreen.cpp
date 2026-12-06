#include "RadioTestScreen.h"
#include <cstdio>

void RadioTestScreen::enter()
{
    found = radio.begin(pins);

    if (found)
    {
        radio.startRssi(store.value.frequencyKhz());
    }

    lastDraw = 0;
}

bool RadioTestScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (found) radio.sleep();
        return false;
    }

    if (event == Input::Event::Confirm || event == Input::Event::Push)
    {
        enter();   // повторить проверку
    }

    return true;
}

void RadioTestScreen::update()
{
    if (HAL_GetTick() - lastDraw < 250)
    {
        return;
    }
    lastDraw = HAL_GetTick();

    char line[24];

    display.clear();
    display.drawTextCentered(10, "RADIO TEST");
    display.drawLine(0, 13, Display::WIDTH - 1, 13);

    if (found)
    {
        snprintf(line, sizeof(line), "Chip: 0x%02X  OK", radio.getVersion());
        display.drawText(2, 26, line);

        snprintf(line, sizeof(line), "RSSI: %d dBm", radio.readRssiDbm());
        display.drawText(2, 38, line);

        snprintf(line, sizeof(line), "DIO0:%d DIO1:%d  %lu kHz", radio.dio0(),
            radio.dio1(), static_cast<unsigned long>(store.value.frequencyKhz()));
        display.drawText(2, 50, line);
    }
    else
    {
        const uint8_t v = radio.getVersion();

        snprintf(line, sizeof(line), "NO RESPONSE (0x%02X)", v);
        display.drawText(2, 26, line);
        display.drawText(2, 38, v == 0xFF ? "MISO/NSS wire?" : "Power/GND/MISO?");
        display.drawText(2, 50, "Push: retry");
    }

    display.requestSend();
}
