#include "Menu.h"

void Menu::move(int delta)
{
    selected = (selected + delta + ITEM_COUNT) % ITEM_COUNT;
}

void Menu::draw(Display& display) const
{
    static const char* const items[ITEM_COUNT] =
        { "LoRa messages", "Voice record" };

    display.clear();
    display.drawTextCentered(11, "MENU");
    display.drawLine(0, 15, Display::WIDTH - 1, 15);

    for (int i = 0; i < ITEM_COUNT; i++)
    {
        const int y = 32 + i * 18;

        if (i == selected)
        {
            display.drawFrame(0, y - 12, Display::WIDTH, 17);
            display.drawText(4, y, ">");
        }

        display.drawText(16, y, items[i]);
    }

    display.send();
}
