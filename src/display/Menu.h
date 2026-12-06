#pragma once

#include "Display.h"

class Menu
{
public:
    static constexpr int ITEM_COUNT = 6;
    static constexpr int VISIBLE = 4;

    // delta: -1 вверх, +1 вниз (по кругу)
    void move(int delta);
    int getSelected() const { return selected; }
    void draw(Display& display) const;

private:
    int selected = 0;
    mutable int top = 0;
};
