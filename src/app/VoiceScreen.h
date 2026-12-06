#pragma once

#include "AppScreen.h"
#include "../microphone/Microphone.h"
#include "../speaker/Speaker.h"

// Запись голосового и немедленное воспроизведение.
// Не блокирует: update() вызывается из главного цикла.
class VoiceScreen : public AppScreen
{
public:
    // 20 с по 16 КБ/с = 320 КБ из 768 КБ ОЗУ. Остальное - запас
    // под радио, сжатие звука и интерфейс.
    static constexpr uint32_t MAX_SECONDS = 20;

    VoiceScreen(Display& display, Microphone& microphone, Speaker& speaker)
        : display(display), microphone(microphone), speaker(speaker) {}

    void enter() override;

    // false - пользователь выходит в меню
    bool handle(Input::Event event) override;

    void update() override;

private:
    static constexpr uint32_t BLOCKS_PER_SECOND =
        Microphone::SAMPLE_RATE / Microphone::BLOCK_SAMPLES;
    static constexpr uint32_t MAX_BLOCKS = MAX_SECONDS * BLOCKS_PER_SECOND;

    enum class State : uint8_t { Idle, Recording, Playing };

    Display& display;
    Microphone& microphone;
    Speaker& speaker;

    State state = State::Idle;
    uint32_t length = 0;     // записано блоков
    uint32_t position = 0;   // проиграно блоков
    uint32_t lastDraw = 0;

    int16_t recording[MAX_BLOCKS][Microphone::BLOCK_SAMPLES] = {};

    void startRecording();
    void startPlayback();
    void stop();
    void discardMicrophone();
    void draw();
};
