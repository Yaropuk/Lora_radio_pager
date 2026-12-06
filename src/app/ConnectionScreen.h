#pragma once

#include "AppScreen.h"
#include "../settings/Settings.h"

// Настройки связи с другим устройством.
// Push: изменить строку, вращение: значение, Confirm: сохранить во Flash,
// Back: выйти без сохранения.
class ConnectionScreen : public AppScreen
{
public:
    ConnectionScreen(Display& display, SettingsStore& store)
        : display(display), store(store) {}

    void enter() override;
    bool handle(Input::Event event) override;

private:
    static constexpr int ROW_COUNT = 5;

    Display& display;
    SettingsStore& store;
    int row = 0;
    bool editing = false;

    void adjust(int delta);
    void draw();
};
