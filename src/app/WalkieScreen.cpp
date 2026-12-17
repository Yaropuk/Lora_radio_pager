#include "WalkieScreen.h"
#include <cstdio>

static_assert(Microphone::BLOCK_SAMPLES == Speaker::BLOCK_SAMPLES,
    "audio block sizes differ");

void WalkieScreen::enter()
{
    active = service.beginWalkie();
    waitRelease = true;
    talking = false;
    encodeMaxMs = decodeMaxMs = 0;
    encodeFrames = rxFrames = rxPosition = 0;
    playbackReady = false;
    speaker.clear();
    discardMicrophone();
    destroyCodec();
    if (active)
    {
        codec = codec2_create(CODEC2_MODE_2400);
        if (codec == nullptr)
        {
            service.endWalkie();
            active = false;
        }
    }
    draw();
}

bool WalkieScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (active)
        {
            service.setWalkieTalk(false);
            service.endWalkie();
        }
        active = false;
        talking = false;
        destroyCodec();
        speaker.clear();
        return false;
    }
    return true;
}

void WalkieScreen::update()
{
    if (!active)
    {
        discardMicrophone();
        return;
    }

    const bool held = input.isPressed(Input::Event::Push);
    if (waitRelease)
    {
        if (!held) waitRelease = false;
    }
    else if (held != talking)
    {
        switchMode(held);
    }

    if (talking) updateTransmit();
    else updateReceive();

    if (HAL_GetTick() - lastDraw >= 120) draw();
}

void WalkieScreen::switchMode(bool transmit)
{
    destroyCodec();
    talking = transmit;
    encodeFrames = rxFrames = rxPosition = 0;
    playbackReady = false;
    speaker.clear();
    discardMicrophone();
    service.setWalkieTalk(transmit);
    codec = codec2_create(CODEC2_MODE_2400);
    if (codec == nullptr && transmit)
    {
        service.setWalkieTalk(false);
        talking = false;
    }
    draw();
}

void WalkieScreen::updateTransmit()
{
    if (codec == nullptr) return;

    if (encodeFrames < PagerService::LIVE_FRAMES_PER_PACKET)
    {
        int16_t pcm[Microphone::BLOCK_SAMPLES];
        if (!microphone.read(pcm)) return;

        const uint32_t started = HAL_GetTick();
        codec2_encode(codec, encodeData + encodeFrames * PagerProtocol::VOICE_BYTES_PER_FRAME,
                      pcm);
        const uint32_t elapsed = HAL_GetTick() - started;
        if (elapsed > encodeMaxMs) encodeMaxMs = elapsed;
        encodeFrames++;
    }

    if (encodeFrames == PagerService::LIVE_FRAMES_PER_PACKET &&
        service.queueWalkieAudio(encodeData, encodeFrames))
    {
        encodeFrames = 0;
    }
}

void WalkieScreen::updateReceive()
{
    // В режиме прослушивания локальный микрофон не нужен и не должен
    // переполнять DMA-очередь перед следующим нажатием PTT.
    discardMicrophone();
    if (codec == nullptr) return;

    if (playbackReady)
    {
        if (speaker.write(playbackBlock)) playbackReady = false;
        return;
    }

    if (rxPosition >= rxFrames)
    {
        bool newSession = false;
        if (!service.readWalkieAudio(rxData, rxFrames, newSession)) return;
        rxPosition = 0;
        if (newSession) speaker.clear();
    }

    const uint32_t started = HAL_GetTick();
    codec2_decode(codec, playbackBlock,
                  rxData + rxPosition * PagerProtocol::VOICE_BYTES_PER_FRAME);
    const uint32_t elapsed = HAL_GetTick() - started;
    if (elapsed > decodeMaxMs) decodeMaxMs = elapsed;
    rxPosition++;
    playbackReady = true;
}

void WalkieScreen::discardMicrophone()
{
    int16_t block[Microphone::BLOCK_SAMPLES];
    while (microphone.read(block)) {}
}

void WalkieScreen::destroyCodec()
{
    if (codec != nullptr)
    {
        codec2_destroy(codec);
        codec = nullptr;
    }
}

void WalkieScreen::draw()
{
    lastDraw = HAL_GetTick();
    const char* status = "RADIO BUSY / ERROR";
    if (active)
    {
        if (waitRelease) status = "RELEASE PUSH FIRST";
        else if (talking) status = "TX - SPEAK NOW";
        else if (service.walkieReceiving()) status = "RX VOICE";
        else status = "LISTENING";
    }

    char radioLine[28];
    std::snprintf(radioLine, sizeof(radioLine), "RSSI:%d Lost:%lu",
                  static_cast<int>(service.walkieRssi()),
                  static_cast<unsigned long>(service.walkieLost()));
    char timing[28];
    std::snprintf(timing, sizeof(timing), "E:%lu D:%lu ms",
                  static_cast<unsigned long>(encodeMaxMs),
                  static_cast<unsigned long>(decodeMaxMs));

    display.clear();
    display.drawTextCentered(11, "WALKIE SF7/500");
    display.drawLine(0, 15, Display::WIDTH - 1, 15);
    display.drawTextCentered(29, status);
    display.drawTextCentered(42, radioLine);
    display.drawTextCentered(54, timing);
    display.drawTextCentered(63, "Hold PUSH Back:exit");
    display.requestSend();
}
