#pragma once

#include "AppScreen.h"
#include "../microphone/Microphone.h"
#include "../speaker/Speaker.h"
#include "../service/PagerService.h"

extern "C" {
#include "codec2.h"
}

// Полудуплексная рация: удерживать Confirm для передачи, отпустить для приёма.
// Два кадра Codec2 (40 мс) передаются одним LoRa-пакетом SF7/BW500 без ACK.
class WalkieScreen : public AppScreen
{
public:
    WalkieScreen(Display& display, Microphone& microphone, Speaker& speaker,
                 PagerService& service, Input& input)
        : display(display), microphone(microphone), speaker(speaker),
          service(service), input(input) {}

    void enter() override;
    bool handle(Input::Event event) override;
    void update() override;

private:
    Display& display;
    Microphone& microphone;
    Speaker& speaker;
    PagerService& service;
    Input& input;

    bool active = false;
    bool waitRelease = true;
    bool talking = false;
    uint32_t lastDraw = 0;
    uint32_t encodeMaxMs = 0;
    uint32_t decodeMaxMs = 0;

    CODEC2* codec = nullptr;
    uint8_t encodeFrames = 0;
    uint8_t encodeData[PagerService::LIVE_DATA_SIZE] = {};

    uint8_t rxFrames = 0;
    uint8_t rxPosition = 0;
    uint8_t rxData[PagerService::LIVE_DATA_SIZE] = {};
    int16_t playbackBlock[Speaker::BLOCK_SAMPLES] = {};
    bool playbackReady = false;

    void switchMode(bool transmit);
    void updateTransmit();
    void updateReceive();
    void discardMicrophone();
    void destroyCodec();
    void draw();
};
