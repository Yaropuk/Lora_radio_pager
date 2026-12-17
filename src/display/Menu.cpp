#include "Menu.h"

void Menu::move(int delta)
{
    selected = (selected + delta + ITEM_COUNT) % ITEM_COUNT;
}

void Menu::draw(Display& display) const
{
    static const char* const items[ITEM_COUNT] =
    {
        "Walkie-talkie", "LoRa messages", "Voice message",
        "Connection", "Radio test", "Spectrum"
    };

    if (selected < top) top = selected;
    if (selected >= top + VISIBLE) top = selected - VISIBLE + 1;

    display.clear();

    for (int row = 0; row < VISIBLE; row++)
    {
        const int item = top + row;
        const int y = 12 + row * 15;

        if (item == selected)
        {
            display.drawFrame(0, y - 11, Display::WIDTH, 15);
        }

        display.drawText(6, y, items[item]);
    }

    display.requestSend();
}
