#include "MessagesScreen.h"
#include <cstdio>
#include <cstring>

namespace
{
    constexpr char ALPHABET[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,!?-:+";
    constexpr int ALPHABET_SIZE = sizeof(ALPHABET) - 1;
}

void MessagesScreen::enter()
{
    state = State::Menu;
    menuRow = inboxRow = 0;
    draw();
}

void MessagesScreen::adjustCharacter(int delta)
{
    int index = 0;
    for (int i = 0; i < ALPHABET_SIZE; i++)
        if (ALPHABET[i] == editCharacter) index = i;
    index = (index + delta + ALPHABET_SIZE) % ALPHABET_SIZE;
    editCharacter = ALPHABET[index];
}

bool MessagesScreen::handle(Input::Event event)
{
    if (state == State::Sending)
    {
        if (event == Input::Event::Back && !service.busy()) state = State::Menu;
        draw();
        return true;
    }

    if (event == Input::Event::Back)
    {
        if (state == State::Compose && length > 0)
        {
            text[--length] = '\0';
        }
        else if (state == State::Menu)
        {
            return false;
        }
        else
        {
            state = State::Menu;
        }
        draw();
        return true;
    }

    if (state == State::Menu)
    {
        if (event == Input::Event::Left || event == Input::Event::Right)
            menuRow = (menuRow + (event == Input::Event::Right ? 1 : MENU_ITEMS - 1)) % MENU_ITEMS;
        else if (event == Input::Event::Push || event == Input::Event::Confirm)
        {
            if (menuRow == 0)
            {
                state = State::Compose;
                length = 0;
                text[0] = '\0';
                editCharacter = 'A';
            }
            else
            {
                state = State::Inbox;
                inboxRow = 0;
            }
        }
    }
    else if (state == State::Compose)
    {
        if (event == Input::Event::Left || event == Input::Event::Right)
            adjustCharacter(event == Input::Event::Right ? 1 : -1);
        else if (event == Input::Event::Push && length < PagerProtocol::MAX_TEXT)
        {
            text[length++] = editCharacter;
            text[length] = '\0';
            editCharacter = 'A';
        }
        else if (event == Input::Event::Confirm && length > 0)
        {
            if (service.sendText(text)) state = State::Sending;
        }
    }
    else if (state == State::Inbox && service.textCount() > 0 &&
             (event == Input::Event::Left || event == Input::Event::Right))
    {
        const uint32_t count = service.textCount();
        inboxRow = (inboxRow + (event == Input::Event::Right ? 1 : count - 1)) % count;
    }

    draw();
    return true;
}

void MessagesScreen::update()
{
    if (state == State::Sending && !service.busy())
    {
        if (std::strcmp(service.status(), "Text delivered") == 0)
            state = State::Menu;
    }
    if (HAL_GetTick() - lastDraw >= 200) draw();
}

void MessagesScreen::draw()
{
    lastDraw = HAL_GetTick();
    display.clear();
    if (state == State::Menu) drawMenu();
    else if (state == State::Compose) drawCompose();
    else if (state == State::Inbox) drawInbox();
    else
    {
        display.drawTextCentered(12, "SENDING TEXT");
        display.drawTextCentered(34, service.status());
        char counters[28];
        std::snprintf(counters, sizeof(counters), "P:%lu A:%lu E:%lu",
            static_cast<unsigned long>(service.transmittedPackets()),
            static_cast<unsigned long>(service.receivedAcks()),
            static_cast<unsigned long>(service.transmitErrors()));
        display.drawTextCentered(60, counters);
    }
    display.requestSend();
}

void MessagesScreen::drawMenu()
{
    char inbox[24];
    std::snprintf(inbox, sizeof(inbox), "Inbox (%lu)",
                  static_cast<unsigned long>(service.textCount()));
    display.drawTextCentered(11, "LORA MESSAGES");
    display.drawText(8, 31, menuRow == 0 ? "> Write text" : "  Write text");
    display.drawText(8, 47, menuRow == 1 ? "> " : "  ");
    display.drawText(20, 47, inbox);
    display.drawTextCentered(61, service.status());
}

void MessagesScreen::drawCompose()
{
    display.drawText(0, 9, "WRITE  OK:send");
    display.drawLine(0, 12, Display::WIDTH - 1, 12);

    char line[22];
    const uint32_t start = length > 40 ? length - 40 : 0;
    for (int row = 0; row < 2; row++)
    {
        const uint32_t offset = start + row * 20;
        if (offset >= length) break;
        const uint32_t count = (length - offset) > 20 ? 20 : length - offset;
        std::memcpy(line, text + offset, count);
        line[count] = '\0';
        display.drawText(0, 27 + row * 12, line);
    }

    char editor[24];
    std::snprintf(editor, sizeof(editor), "[%c]  %lu/%u", editCharacter,
                  static_cast<unsigned long>(length),
                  static_cast<unsigned>(PagerProtocol::MAX_TEXT));
    display.drawText(0, 52, editor);
    display.drawText(0, 62, "Push:char Back:del");
}

void MessagesScreen::drawInbox()
{
    if (service.textCount() == 0)
    {
        display.drawTextCentered(12, "INBOX EMPTY");
        display.drawTextCentered(61, "Back: menu");
        return;
    }
    const PagerService::TextMessage* message = service.textAt(inboxRow);
    if (message == nullptr) return;

    char header[28];
    std::snprintf(header, sizeof(header), "%lu/%lu From:%u %ddBm",
                  static_cast<unsigned long>(inboxRow + 1),
                  static_cast<unsigned long>(service.textCount()), message->source,
                  static_cast<int>(message->rssi));
    display.drawText(0, 9, header);
    display.drawLine(0, 12, Display::WIDTH - 1, 12);
    drawWrapped(message->text, 25, 3);
    display.drawTextCentered(62, "Turn:prev Back:menu");
}

void MessagesScreen::drawWrapped(const char* value, int y, int lines)
{
    const uint32_t length = std::strlen(value);
    for (int row = 0; row < lines; row++)
    {
        const uint32_t offset = row * 20;
        if (offset >= length) break;
        char line[21];
        const uint32_t count = length - offset > 20 ? 20 : length - offset;
        std::memcpy(line, value + offset, count);
        line[count] = '\0';
        display.drawText(0, y + row * 12, line);
    }
}
