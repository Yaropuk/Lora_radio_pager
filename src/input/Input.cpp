#include "Input.h"

void Input::begin(const Pins& newPins)
{
    pins = newPins;

    buttons[0] = { pins.encoderPush, Event::Push, false, 0 };
    buttons[1] = { pins.confirm, Event::Confirm, false, 0 };
    buttons[2] = { pins.back, Event::Back, false, 0 };

    pins.encoderA.configure(GPIO_MODE_INPUT, GPIO_PULLUP);
    pins.encoderB.configure(GPIO_MODE_INPUT, GPIO_PULLUP);

    for (Button& button : buttons)
    {
        button.pin.configure(GPIO_MODE_INPUT, GPIO_PULLUP);
    }

    HAL_Delay(5);   // дать подтяжкам зарядить линии

    rotation = readRotation();

    for (Button& button : buttons)
    {
        button.pressed = !button.pin.read();
    }

    ready = true;
}

uint8_t Input::readRotation() const
{
    return static_cast<uint8_t>(
        (pins.encoderA.read() << 1) | pins.encoderB.read());
}

void Input::tick()
{
    if (!ready)
    {
        return;
    }

    // Квадратурный декодер: дребезг даёт +1 и -1 и взаимно гасится
    static const int8_t table[16] =
        { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

    const uint8_t current = readRotation();
    steps += table[(rotation << 2) | current];
    rotation = current;

    if (steps >= STEPS_PER_DETENT)
    {
        steps = 0;
        push(Event::Right);
    }
    else if (steps <= -STEPS_PER_DETENT)
    {
        steps = 0;
        push(Event::Left);
    }

    // Кнопки с подавлением дребезга, событие - в момент нажатия
    for (Button& button : buttons)
    {
        const bool down = !button.pin.read();

        if (down == button.pressed)
        {
            button.debounce = 0;
        }
        else if (++button.debounce >= DEBOUNCE_MS)
        {
            button.debounce = 0;
            button.pressed = down;

            if (down)
            {
                push(button.event);
            }
        }
    }
}

void Input::push(Event event)
{
    const uint32_t next = (head + 1) % QUEUE_SIZE;

    if (next != tail)
    {
        queue[head] = event;
        __DMB();
        head = next;
    }
}

Input::Event Input::poll()
{
    if (tail == head)
    {
        return Event::None;
    }

    __DMB();
    const Event event = queue[tail];
    tail = (tail + 1) % QUEUE_SIZE;

    return event;
}

bool Input::isPressed(Event event) const
{
    for (const Button& button : buttons)
    {
        if (button.event == event) return button.pressed;
    }
    return false;
}
