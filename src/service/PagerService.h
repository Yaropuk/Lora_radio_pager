#pragma once

#include "../protocol/PagerProtocol.h"
#include "../radio/Sx1278.h"
#include "../settings/Settings.h"

// Надёжные сообщения используют ACK и stop-and-wait. Walkie-talkie работает
// отдельным быстрым потоком без ACK: 2 кадра Codec2 (40 мс) в одном пакете.
class PagerService
{
public:
    static constexpr uint32_t TEXT_INBOX_SIZE = 4;
    static constexpr uint8_t MAX_ATTEMPTS = 5;
    static constexpr uint8_t LIVE_FRAMES_PER_PACKET = 2;
    static constexpr uint32_t LIVE_DATA_SIZE =
        LIVE_FRAMES_PER_PACKET * PagerProtocol::VOICE_BYTES_PER_FRAME;
    static constexpr uint32_t LIVE_BANDWIDTH_KHZ = 500;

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

    // Быстрый полудуплексный режим рации. Вход возможен только без исходящего
    // надёжного сообщения; одновременно два устройства передавать не должны.
    bool beginWalkie();
    void endWalkie();
    bool walkieEnabled() const { return walkieActive; }
    void setWalkieTalk(bool talk);
    bool walkieTalk() const { return walkieTalking; }
    bool queueWalkieAudio(const uint8_t* data, uint8_t frames);
    bool readWalkieAudio(uint8_t* data, uint8_t& frames, bool& newSession);
    bool walkieReceiving() const
    {
        return walkieActive && !walkieTalking &&
            HAL_GetTick() - liveRxLastSeen < 350;
    }
    uint32_t walkieLost() const { return liveRxLost; }
    uint32_t walkieDropped() const { return liveRxDropped; }
    int16_t walkieRssi() const { return liveRxRssi; }

    const char* status() const { return statusText; }
    int lastPeerRssi() const { return peerRssi; }
    uint32_t lastPeerSeen() const { return peerSeen; }
    uint32_t outgoingProgress() const;
    uint32_t incomingProgress() const;

    // Счётчики для диагностики связи на экране.
    uint32_t transmittedPackets() const { return txPacketCount; }
    uint32_t receivedPackets() const { return rxPacketCount; }
    uint32_t receivedAcks() const { return ackPacketCount; }
    uint32_t transmitErrors() const { return txErrorCount; }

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

    struct LiveBlock
    {
        uint8_t frames = 0;
        bool newSession = false;
        uint8_t data[LIVE_DATA_SIZE] = {};
    };

    static constexpr uint32_t LIVE_QUEUE_SIZE = 8;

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

    // Нужно отвечать даже на повтор последнего фрагмента: его ACK мог потеряться
    // уже после того, как приёмник успешно закрыл запись.
    bool completedVoiceValid = false;
    uint16_t completedVoiceId = 0;
    uint8_t completedVoiceSource = 0;
    uint16_t completedVoiceTotal = 0;

    uint8_t receivedVoice[PagerProtocol::MAX_VOICE_BYTES] = {};
    PagerProtocol::VoiceInfo receivedVoiceInfo = {};
    uint8_t receivedVoiceSource = 0;
    bool voiceAvailable = false;

    bool walkieActive = false;
    bool walkieTalking = false;
    bool liveTxPending = false;
    uint8_t liveTxFrames = 0;
    uint8_t liveTxData[LIVE_DATA_SIZE] = {};
    uint16_t liveTxMessageId = 0;
    uint16_t liveTxSequence = 0;

    LiveBlock liveRxQueue[LIVE_QUEUE_SIZE] = {};
    uint32_t liveRxHead = 0;
    uint32_t liveRxTail = 0;
    bool liveRxHaveSession = false;
    uint16_t liveRxMessageId = 0;
    uint16_t liveRxLastSequence = 0;
    uint32_t liveRxLastSeen = 0;
    uint32_t liveRxLost = 0;
    uint32_t liveRxDropped = 0;
    int16_t liveRxRssi = 0;

    int peerRssi = 0;
    uint32_t peerSeen = 0;
    char statusText[32] = "Radio init";
    uint32_t txPacketCount = 0;
    uint32_t rxPacketCount = 0;
    uint32_t ackPacketCount = 0;
    uint32_t txErrorCount = 0;

    bool applySettings();
    void processOutgoing();
    void processReceived(const PagerProtocol::Packet& packet, int16_t rssi);
    void processAck(const PagerProtocol::Packet& ack);
    void receiveText(const PagerProtocol::Packet& packet, int16_t rssi);
    void receiveVoiceStart(const PagerProtocol::Packet& packet);
    void receiveVoiceData(const PagerProtocol::Packet& packet);
    void sendAck(const PagerProtocol::Packet& original);
    bool transmitCurrent();
    bool buildCurrent(PagerProtocol::Packet& packet);
    void processWalkieTx();
    void receiveWalkie(const PagerProtocol::Packet& packet, int16_t rssi);
    void clearLiveRx();
    void setStatus(const char* text);
    static uint32_t min(uint32_t a, uint32_t b) { return a < b ? a : b; }
};
