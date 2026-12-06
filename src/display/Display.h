
#pragma once

#include "stm32u5xx_hal.h"
#include "u8g2.h"
#include "../common/Pin.h"

class Display
{
public:
    Display();

    // Инициализация дисплея
    bool begin(const Pin& sda, const Pin& scl);

    // Управление буфером
    void clear();
    void send();             // целиком, блокирует (около 0,3 с)

    // Отправка по одной строке из 8 за вызов step(): звук не прерывается.
    void requestSend();
    void step();

    // Текст
    void setFont(const uint8_t* font);
    void drawText(int x, int y, const char* text);
    void drawTextCentered(int y, const char* text);

    // Графические элементы
    void drawFrame(int x, int y, int width, int height);
    void drawBox(int x, int y, int width, int height);
    void drawLine(int x1, int y1, int x2, int y2);

    // Индикатор прогресса (0–100)
    void drawProgressBar(
        int x,
        int y,
        int width,
        int height,
        int value
    );

    // Готовый экран сообщения
    void showMessage(
        const char* title,
        const char* message
    );

    // Размеры экрана
    static constexpr int WIDTH = 128;
    static constexpr int HEIGHT = 64;

private:
    u8g2_t u8g2;

    bool initialized;
    bool pending = false;
    bool again = false;
    uint8_t nextRow = 0;

    void delayMicroseconds(uint32_t us);
};
