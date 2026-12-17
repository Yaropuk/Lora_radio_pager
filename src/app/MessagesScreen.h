#pragma once

#include "AppScreen.h"
#include "../service/PagerService.h"

// Внутреннее меню: редактор текста и входящие. В редакторе вращение меняет
// символ, Push подтверждает символ, Confirm отправляет, Back удаляет символ.
class MessagesScreen : public AppScreen
{
public:
    MessagesScreen(Display& display, PagerService& service)
        : display(display), service(service) {}

    void enter() override;
    bool handle(Input::Event event) override;
    void update() override;

private:
    enum class State : uint8_t { Menu, Compose, Inbox, Sending };
    static constexpr uint32_t MENU_ITEMS = 2;

    Display& display;
    PagerService& service;
    State state = State::Menu;
    uint32_t menuRow = 0;
    uint32_t inboxRow = 0;
    char text[PagerProtocol::MAX_TEXT + 1] = {};
    uint32_t length = 0;
    char editCharacter = 'A';
    uint32_t lastDraw = 0;

    void adjustCharacter(int delta);
    void draw();
    void drawMenu();
    void drawCompose();
    void drawInbox();
    void drawWrapped(const char* value, int y, int lines);
};
