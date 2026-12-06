#pragma once

#include "AppScreen.h"

// Заглушка для функций, которые ещё не сделаны
class StubScreen : public AppScreen
{
public:
    StubScreen(Display& display, const char* title, const char* text)
        : display(display), title(title), text(text) {}

    void enter() override { display.showMessage(title, text); }
    bool handle(Input::Event event) override
    {
        return event != Input::Event::Back;
    }

private:
    Display& display;
    const char* title;
    const char* text;
};
