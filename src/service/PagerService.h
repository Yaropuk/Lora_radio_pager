#pragma once

#include "../protocol/PagerProtocol.h"
#include "../radio/Sx1278.h"
#include "../settings/Settings.h"

// Фоновый полудуплексный обмен. Каждый пакет подтверждается; голосовое
// сообщение передаётся stop-and-wait фрагментами по 96 байт.
class PagerService
{
public:
    static constexpr uint32_t TEXT_INBOX_SIZE = 4;
    static constexpr uint8_t MAX_ATTEMPTS = 5;

    struct TextMessage
    {
        uint8_t source = 0;
        uint16_t id = 0;
        int16_t rssi = 0;
        char text[PagerProtocol::MAX_TEXT + 1] = {};
    };

    PagerService(Sx1278& radio, SettingsStore& settings)
        : radio(radio), settings(settings) {}

    bool begin(const Sx1278::Pins& pins);
    void update(bool allowRadio = true);

    bool sendText(const char* text);
    bool sendVoice(const uint8_t* data, const PagerProtocol::VoiceInfo& info);
    bool busy() const { return outgoing.active; }
    bool ready() const { return radioReady; }

    uint32_t textCount() const { return textCountValue; }
    const TextMessage* textAt(uint32_t newestFirst) const;

    bool hasVoice() const { return voiceAvailable; }
    const uint8_t* voiceData() const { return receivedVoice; }
    const PagerProtocol::VoiceInfo& voiceInfo() const { return receivedVoiceInfo; }
    uint8_t voiceSource() const { return receivedVoiceSource; }

    const char* status() const { return statusText; }
    int lastPeerRssi() const { return peerRssi; }
    uint32_t lastPeerSeen() const { return peerSeen; }
    uint32_t outgoingProgress() const;
    uint32_t incomingProgress() const;

private:
    struct Outgoing
    {
        bool active = false;
        bool voice = false;
        bool startPhase = false;
        uint16_t messageId = 0;
        uint16_t sequence = 0;
        uint16_t total = 1;
        uint8_t attempts = 1;
        uint32_t nextAttempt = 0;
        const uint8_t* voiceData = nullptr;
        PagerProtocol::VoiceInfo voiceInfo = {};
        uint8_t text[PagerProtocol::MAX_TEXT] = {};
        uint8_t textLength = 0;
    };

    Sx1278& radio;
    SettingsStore& settings;
    bool radioReady = false;
    bool suspended = false;
    uint32_t settingsSignature = 0xFFFFFFFFUL;
    uint32_t ackTimeoutMs = 2000;
    uint16_t nextMessageId = 1;
    Outgoing outgoing = {};

    TextMessage textInbox[TEXT_INBOX_SIZE] = {};
    uint32_t textHead = 0;
    uint32_t textCountValue = 0;
    bool haveLastText = false;
    uint8_t lastTextSource = 0;
    uint16_t lastTextId = 0;

    bool incomingVoice = false;
    uint16_t incomingVoiceId = 0;
    uint8_t incomingVoiceSource = 0;
    uint16_t incomingNextSequence = 0;
    uint16_t incomingTotal = 0;
    uint32_t incomingBytes = 0;
    PagerProtocol::VoiceInfo incomingInfo = {};

    uint8_t receivedVoice[PagerProtocol::MAX_VOICE_BYTES] = {};
    PagerProtocol::VoiceInfo receivedVoiceInfo = {};
    uint8_t receivedVoiceSource = 0;
    bool voiceAvailable = false;

    int peerRssi = 0;
    uint32_t peerSeen = 0;
    char statusText[32] = "Radio init";

    bool applySettings();
    void processOutgoing();
    void processReceived(const PagerProtocol::Packet& packet, int16_t rssi);
    void processAck(const PagerProtocol::Packet& packet);
    void receiveText(const PagerProtocol::Packet& packet, int16_t rssi);
    void receiveVoiceStart(const PagerProtocol::Packet& packet);
    void receiveVoiceData(const PagerProtocol::Packet& packet);
    void sendAck(const PagerProtocol::Packet& original);
    bool transmitCurrent();
    bool buildCurrent(PagerProtocol::Packet& packet);
    void setStatus(const char* text);
    static uint32_t min(uint32_t a, uint32_t b) { return a < b ? a : b; }
};
