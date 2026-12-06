#pragma once

#include "../display/Display.h"
#include "../input/Input.h"

// Общий интерфейс экранов, выбираемых из меню
class AppScreen
{
public:
    virtual void enter() = 0;

    // false - выйти в меню
    virtual bool handle(Input::Event event) = 0;

    // Вызывается из главного цикла как можно чаще, не блокирует надолго
    virtual void update() {}

protected:
    ~AppScreen() = default;   // не удаляются через указатель на базу
};
