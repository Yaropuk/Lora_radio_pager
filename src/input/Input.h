#pragma once

#include "../common/Pin.h"

// Энкодер с кнопкой и две отдельные кнопки.
// Все контакты замыкаются на GND, подтяжки внутренние.
class Input
{
public:
    struct Pins
    {
        Pin encoderPush;
        Pin encoderA;
        Pin encoderB;
        Pin confirm;
        Pin back;
    };

    enum class Event : uint8_t
    {
        None,
        Left,
        Right,
        Push,       // кнопка энкодера
        Confirm,
        Back
    };

    void begin(const Pins& newPins);

    // Вызывать каждую 1 мс (из SysTick), чтобы нажатия не терялись,
    // пока рисуется дисплей.
    void tick();

    Event poll();

    // Текущее дебаунсированное состояние кнопки (для push-to-talk).
    bool isPressed(Event event) const;

private:
    static constexpr uint32_t DEBOUNCE_MS = 20;
    static constexpr int STEPS_PER_DETENT = 4;   // у некоторых энкодеров 2
    static constexpr uint32_t QUEUE_SIZE = 8;

    struct Button
    {
        Pin pin;
        Event event;
        volatile bool pressed;
        uint32_t debounce;
    };

    Pins pins = {};
    Button buttons[3] = {};
    volatile bool ready = false;

    uint8_t rotation = 0;
    int steps = 0;

    Event queue[QUEUE_SIZE] = {};
    volatile uint32_t head = 0;
    volatile uint32_t tail = 0;

    void push(Event event);
    uint8_t readRotation() const;
};
