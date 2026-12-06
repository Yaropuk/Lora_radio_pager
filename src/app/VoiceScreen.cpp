#include "VoiceScreen.h"
#include <cstdio>

static_assert(Microphone::BLOCK_SAMPLES == Speaker::BLOCK_SAMPLES,
    "block sizes differ");

void VoiceScreen::enter()
{
    state = State::Idle;
    draw();
}

bool VoiceScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (state == State::Idle)
        {
            return false;
        }

        // Во время записи или проигрывания Back - только остановка
        stop();
    }
    else if (event == Input::Event::Push)
    {
        if (state == State::Idle) startRecording();
        else if (state == State::Recording) startPlayback();
        else stop();
    }
    else if (event == Input::Event::Confirm && state == State::Idle)
    {
        startPlayback();   // повторить последнюю запись
    }

    return true;
}

void VoiceScreen::update()
{
    if (state == State::Recording)
    {
        while (length < MAX_BLOCKS && microphone.read(recording[length]))
        {
            length++;
        }

        if (length >= MAX_BLOCKS)
        {
            startPlayback();
        }
    }
    else
    {
        discardMicrophone();
    }

    if (state == State::Playing)
    {
        while (position < length && speaker.write(recording[position]))
        {
            position++;
        }

        if (position >= length && speaker.isIdle())
        {
            stop();
        }
    }

    if (state != State::Idle && HAL_GetTick() - lastDraw >= 100)
    {
        draw();
    }
}

void VoiceScreen::startRecording()
{
    discardMicrophone();
    length = 0;
    state = State::Recording;
    draw();
}

void VoiceScreen::startPlayback()
{
    position = 0;
    state = length > 0 ? State::Playing : State::Idle;
    draw();
}

void VoiceScreen::stop()
{
    speaker.clear();
    state = State::Idle;
    draw();
}

void VoiceScreen::discardMicrophone()
{
    int16_t block[Microphone::BLOCK_SAMPLES];

    while (microphone.read(block)) {}
}

void VoiceScreen::draw()
{
    lastDraw = HAL_GetTick();

    const char* title = "VOICE RECORD";
    const char* hint = "Push:rec  OK:play";
    uint32_t current = 0;
    uint32_t total = MAX_BLOCKS;

    if (state == State::Recording)
    {
        title = "RECORDING";
        hint = "Push: stop";
        current = length;
    }
    else if (state == State::Playing)
    {
        title = "PLAYING";
        hint = "Push: stop";
        current = position;
        total = length;
    }

    char time[24];
    snprintf(time, sizeof(time), "%lu / %lu s",
        static_cast<unsigned long>(current / BLOCKS_PER_SECOND),
        static_cast<unsigned long>(total / BLOCKS_PER_SECOND));

    display.clear();
    display.drawTextCentered(11, title);
    display.drawLine(0, 15, Display::WIDTH - 1, 15);
    display.drawTextCentered(29, time);
    display.drawProgressBar(2, 34, 124, 12,
        static_cast<int>(current * 100 / total));
    display.drawTextCentered(61, hint);
    display.requestSend();
}
