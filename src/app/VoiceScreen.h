#pragma once

#include "AppScreen.h"
#include "../microphone/Microphone.h"
#include "../speaker/Speaker.h"
#include "../service/PagerService.h"

extern "C" {
#include "codec2.h"
}

// Voice message → Outgoing (запись/сохранение/отправка) или Inbox (приём).
class VoiceScreen : public AppScreen
{
public:
    static constexpr uint32_t MAX_SECONDS = 20;

    VoiceScreen(Display& display, Microphone& microphone, Speaker& speaker,
                PagerService& service)
        : display(display), microphone(microphone), speaker(speaker), service(service) {}

    void enter() override;
    bool handle(Input::Event event) override;
    void update() override;

private:
    static constexpr uint32_t BLOCKS_PER_SECOND =
        Microphone::SAMPLE_RATE / Microphone::BLOCK_SAMPLES;
    static constexpr uint32_t MAX_BLOCKS = MAX_SECONDS * BLOCKS_PER_SECOND;
    static constexpr uint32_t MENU_ITEMS = 2;
    static_assert(Microphone::BLOCK_SAMPLES == 160, "Codec2 2400 uses 160 samples");
    static_assert(MAX_BLOCKS == PagerProtocol::MAX_VOICE_FRAMES);

    enum class State : uint8_t
    {
        Menu, Outgoing, Recording, Encoding, Saved, Inbox, Playing,
        DecodingLocal, DecodingRemote, Sending
    };

    Display& display;
    Microphone& microphone;
    Speaker& speaker;
    PagerService& service;

    State state = State::Menu;
    uint32_t menuRow = 0;
    uint32_t length = 0;
    uint32_t playLength = 0;
    uint32_t position = 0;
    uint32_t encodedFrames = 0;
    uint32_t decodePosition = 0;
    uint32_t decodeTotal = 0;
    uint32_t lastDraw = 0;
    uint32_t encodeTotalMs = 0;
    uint32_t encodeMaxMs = 0;
    bool encodedReady = false;
    bool pcmLocal = true;
    bool inboxContext = false;
    CODEC2* codec = nullptr;

    // Временное хранилище сохраняется при выходе из экрана и стирается только
    // новой записью или перезагрузкой. PCM-буфер повторно используется для RX.
    int16_t recording[MAX_BLOCKS][Microphone::BLOCK_SAMPLES] = {};
    uint8_t encoded[PagerProtocol::MAX_VOICE_BYTES] = {};
    uint8_t remoteEncoded[PagerProtocol::MAX_VOICE_BYTES] = {};

    void openSelected();
    void startRecording();
    void startEncoding();
    void startPlayback();
    void startDecoding(bool remote);
    void sendLocal();
    void stop();
    void discardMicrophone();
    void destroyCodec();
    void draw();
    void drawMenu();
    void drawInbox();
    void drawWorkflow();
};
