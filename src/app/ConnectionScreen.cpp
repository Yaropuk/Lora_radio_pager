#include "ConnectionScreen.h"
#include <cstdio>

void ConnectionScreen::enter()
{
    store.load();   // отбросить несохранённые правки
    row = 0;
    editing = false;
    draw();
}

static uint8_t wrap(int value, int low, int high)
{
    if (value < low) value = high;
    if (value > high) value = low;
    return static_cast<uint8_t>(value);
}

void ConnectionScreen::adjust(int delta)
{
    Settings& s = store.value;

    switch (row)
    {
    case 0: s.myId = wrap(s.myId + delta, 1, 250); break;
    case 1: s.peerId = wrap(s.peerId + delta, 1, 250); break;
    case 2: s.channel = wrap(s.channel + delta, 0, Settings::CHANNEL_COUNT - 1); break;
    case 3: s.powerDbm = wrap(s.powerDbm + delta, 2, 17); break;
    case 4: s.range = wrap(s.range + delta, 0, Settings::RANGE_COUNT - 1); break;
    }
}

bool ConnectionScreen::handle(Input::Event event)
{
    switch (event)
    {
    case Input::Event::Back:
        if (editing)
        {
            editing = false;
            break;
        }
        return false;

    case Input::Event::Left:
    case Input::Event::Right:
    {
        const int delta = event == Input::Event::Right ? 1 : -1;

        if (editing) adjust(delta);
        else row = (row + delta + ROW_COUNT) % ROW_COUNT;
        break;
    }

    case Input::Event::Push:
        editing = !editing;
        break;

    case Input::Event::Confirm:
        editing = false;
        display.showMessage(store.save() ? "SAVED" : "SAVE ERROR", "Flash");
        HAL_Delay(700);
        break;

    default:
        return true;
    }

    draw();
    return true;
}

void ConnectionScreen::draw()
{
    const Settings& s = store.value;
    static const char* const labels[ROW_COUNT] =
        { "My ID", "Peer ID", "Channel", "Power", "Range" };
    static const char* const ranges[Settings::RANGE_COUNT] =
        { "Fast", "Normal", "Far" };

    display.clear();

    for (int i = 0; i < ROW_COUNT; i++)
    {
        const int y = 11 + i * 12;
        char value[20];

        switch (i)
        {
        case 0: snprintf(value, sizeof(value), "%u", s.myId); break;
        case 1: snprintf(value, sizeof(value), "%u", s.peerId); break;
        case 2:
            snprintf(value, sizeof(value), "%u (%lu.%03lu)", s.channel,
                static_cast<unsigned long>(s.frequencyKhz() / 1000),
                static_cast<unsigned long>(s.frequencyKhz() % 1000));
            break;
        case 3: snprintf(value, sizeof(value), "%u dBm", s.powerDbm); break;
        default: snprintf(value, sizeof(value), "%s", ranges[s.range]); break;
        }

        if (i == row)
        {
            display.drawText(0, y, editing ? "*" : ">");
        }

        display.drawText(8, y, labels[i]);
        display.drawText(56, y, value);
    }

    display.requestSend();
}
