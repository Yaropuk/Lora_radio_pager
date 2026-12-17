#include "PagerService.h"
#include <cstdio>
#include <cstring>

bool PagerService::begin(const Sx1278::Pins& pins)
{
    radioReady = radio.begin(pins);
    setStatus(radioReady ? "Radio ready" : "Radio error");
    if (radioReady) applySettings();
    return radioReady;
}

bool PagerService::applySettings()
{
    const Settings& s = settings.value;
    const uint32_t signature = s.myId | (s.peerId << 8) |
        (s.channel << 16) | (s.powerDbm << 20) | (s.range << 28);
    if (signature == settingsSignature) return radioReady;

    static constexpr uint8_t spreading[Settings::RANGE_COUNT] = {7, 9, 11};
    static constexpr uint32_t timeouts[Settings::RANGE_COUNT] = {1200, 2500, 7000};
    ackTimeoutMs = timeouts[s.range];

    const uint8_t sf = walkieActive ? 7 : spreading[s.range];
    const uint32_t bandwidth = walkieActive ? LIVE_BANDWIDTH_KHZ : 125;
    radioReady = radio.configureLoRa(s.frequencyKhz(), sf, s.powerDbm, bandwidth);
    if (radioReady) settingsSignature = signature;
    return radioReady;
}

void PagerService::update(bool allowRadio)
{
    if (!allowRadio)
    {
        if (!suspended && radioReady) radio.sleep();
        suspended = true;
        return;
    }
    if (suspended)
    {
        suspended = false;
        settingsSignature = 0xFFFFFFFFUL;
        applySettings();
        if (outgoing.active) outgoing.nextAttempt = HAL_GetTick();
    }
    if (!applySettings()) return;

    radio.poll();
    if (radio.takeTxFailed())
    {
        txErrorCount++;
        if (outgoing.active) outgoing.nextAttempt = HAL_GetTick() + 20;
    }
    radio.takeTxDone();

    Sx1278::Packet raw;
    if (radio.read(raw))
    {
        PagerProtocol::Packet packet;
        if (PagerProtocol::decode(raw.data, raw.length, packet) &&
            packet.destination == settings.value.myId &&
            packet.source == settings.value.peerId)
        {
            peerRssi = raw.rssi;
            peerSeen = HAL_GetTick();
            rxPacketCount++;
            processReceived(packet, raw.rssi);
        }
    }

    if (walkieActive) processWalkieTx();
    else processOutgoing();
}

bool PagerService::sendText(const char* text)
{
    if (!radioReady || walkieActive || outgoing.active || text == nullptr ||
        settings.value.myId == settings.value.peerId) return false;
    const uint32_t length = std::strlen(text);
    if (length == 0 || length > PagerProtocol::MAX_TEXT) return false;

    outgoing = Outgoing{};
    outgoing.active = true;
    outgoing.messageId = nextMessageId++;
    if (nextMessageId == 0) nextMessageId = 1;
    outgoing.textLength = static_cast<uint8_t>(length);
    std::memcpy(outgoing.text, text, length);
    outgoing.nextAttempt = HAL_GetTick();
    outgoing.attempts = 1;
    setStatus("Sending text");
    return true;
}

bool PagerService::sendVoice(const uint8_t* data,
                             const PagerProtocol::VoiceInfo& info)
{
    if (!radioReady || walkieActive || outgoing.active || data == nullptr ||
        info.frames == 0 || info.frames > PagerProtocol::MAX_VOICE_FRAMES ||
        info.bytes != info.frames * PagerProtocol::VOICE_BYTES_PER_FRAME ||
        settings.value.myId == settings.value.peerId) return false;

    outgoing = Outgoing{};
    outgoing.active = true;
    outgoing.voice = true;
    outgoing.startPhase = true;
    outgoing.messageId = nextMessageId++;
    if (nextMessageId == 0) nextMessageId = 1;
    outgoing.voiceData = data;
    outgoing.voiceInfo = info;
    outgoing.nextAttempt = HAL_GetTick();
    outgoing.attempts = 1;
    setStatus("Sending voice");
    return true;
}

bool PagerService::buildCurrent(PagerProtocol::Packet& packet)
{
    packet = PagerProtocol::Packet{};
    packet.source = settings.value.myId;
    packet.destination = settings.value.peerId;
    packet.messageId = outgoing.messageId;
    packet.sequence = outgoing.sequence;
    packet.total = outgoing.total;

    if (!outgoing.voice)
    {
        packet.type = PagerProtocol::Type::Text;
        packet.payloadLength = outgoing.textLength;
        std::memcpy(packet.payload, outgoing.text, outgoing.textLength);
        return true;
    }

    if (outgoing.startPhase)
    {
        packet.type = PagerProtocol::Type::VoiceStart;
        packet.payloadLength = 16;
        return PagerProtocol::encodeVoiceInfo(outgoing.voiceInfo,
                                               packet.payload, sizeof(packet.payload));
    }

    packet.type = PagerProtocol::Type::VoiceData;
    const uint32_t offset = outgoing.sequence * PagerProtocol::VOICE_CHUNK;
    if (offset >= outgoing.voiceInfo.bytes) return false;
    const uint32_t count = min(PagerProtocol::VOICE_CHUNK,
                               outgoing.voiceInfo.bytes - offset);
    packet.payloadLength = static_cast<uint8_t>(count);
    std::memcpy(packet.payload, outgoing.voiceData + offset, count);
    return true;
}

bool PagerService::transmitCurrent()
{
    PagerProtocol::Packet packet;
    uint8_t bytes[PagerProtocol::MAX_PACKET];
    uint32_t length = 0;
    if (!buildCurrent(packet) ||
        !PagerProtocol::encode(packet, bytes, sizeof(bytes), length) ||
        !radio.transmit(bytes, length))
    {
        outgoing.nextAttempt = HAL_GetTick() + 30;
        return false;
    }
    txPacketCount++;
    outgoing.nextAttempt = HAL_GetTick() + ackTimeoutMs;
    return true;
}

void PagerService::processOutgoing()
{
    if (!outgoing.active || radio.isTransmitting()) return;
    const uint32_t now = HAL_GetTick();
    if (static_cast<int32_t>(now - outgoing.nextAttempt) < 0) return;

    if (outgoing.attempts > MAX_ATTEMPTS)
    {
        outgoing.active = false;
        setStatus("TX failed");
        return;
    }

    if (outgoing.attempts > 1)
    {
        char retry[32];
        std::snprintf(retry, sizeof(retry), "Retry %u/%u",
                      outgoing.attempts - 1, MAX_ATTEMPTS - 1);
        setStatus(retry);
    }

    // Ошибка запуска TX тоже считается попыткой, иначе при неисправном радио
    // экран мог бесконечно оставаться в состоянии отправки.
    transmitCurrent();
    outgoing.attempts++;
}

void PagerService::processReceived(const PagerProtocol::Packet& packet, int16_t rssi)
{
    if (walkieActive)
    {
        if (packet.type == PagerProtocol::Type::LiveAudio) receiveWalkie(packet, rssi);
        return;
    }

    switch (packet.type)
    {
    case PagerProtocol::Type::Text: receiveText(packet, rssi); break;
    case PagerProtocol::Type::VoiceStart: receiveVoiceStart(packet); break;
    case PagerProtocol::Type::VoiceData: receiveVoiceData(packet); break;
    case PagerProtocol::Type::Ack: processAck(packet); break;
    case PagerProtocol::Type::LiveAudio: break;
    }
}

void PagerService::processAck(const PagerProtocol::Packet& ack)
{
    if (!outgoing.active || ack.payloadLength != 1 ||
        ack.messageId != outgoing.messageId || ack.sequence != outgoing.sequence)
        return;

    const PagerProtocol::Type expected = !outgoing.voice ? PagerProtocol::Type::Text :
        (outgoing.startPhase ? PagerProtocol::Type::VoiceStart :
                               PagerProtocol::Type::VoiceData);
    if (ack.payload[0] != static_cast<uint8_t>(expected)) return;
    ackPacketCount++;

    if (!outgoing.voice)
    {
        outgoing.active = false;
        setStatus("Text delivered");
        return;
    }

    if (outgoing.startPhase)
    {
        outgoing.startPhase = false;
        outgoing.sequence = 0;
        outgoing.total = static_cast<uint16_t>((outgoing.voiceInfo.bytes +
            PagerProtocol::VOICE_CHUNK - 1) / PagerProtocol::VOICE_CHUNK);
    }
    else if (++outgoing.sequence >= outgoing.total)
    {
        outgoing.active = false;
        setStatus("Voice delivered");
        return;
    }

    outgoing.attempts = 1;
    outgoing.nextAttempt = HAL_GetTick() + 5;
    char progress[32];
    std::snprintf(progress, sizeof(progress), "Voice %u/%u",
                  outgoing.sequence + 1, outgoing.total);
    setStatus(progress);
}

void PagerService::receiveText(const PagerProtocol::Packet& packet, int16_t rssi)
{
    if (packet.payloadLength == 0 || packet.payloadLength > PagerProtocol::MAX_TEXT)
        return;
    const bool duplicate = haveLastText && lastTextSource == packet.source &&
                           lastTextId == packet.messageId;
    if (!duplicate)
    {
        TextMessage& message = textInbox[textHead];
        message = TextMessage{};
        message.source = packet.source;
        message.id = packet.messageId;
        message.rssi = rssi;
        for (uint32_t i = 0; i < packet.payloadLength; i++)
        {
            const uint8_t c = packet.payload[i];
            message.text[i] = c >= 32 && c <= 126 ? static_cast<char>(c) : '?';
        }
        textHead = (textHead + 1) % TEXT_INBOX_SIZE;
        if (textCountValue < TEXT_INBOX_SIZE) textCountValue++;
        haveLastText = true;
        lastTextSource = packet.source;
        lastTextId = packet.messageId;
        setStatus("Text received");
    }
    sendAck(packet);
}

void PagerService::receiveVoiceStart(const PagerProtocol::Packet& packet)
{
    PagerProtocol::VoiceInfo info;
    if (!PagerProtocol::decodeVoiceInfo(packet, info)) return;

    if (!(incomingVoice && incomingVoiceId == packet.messageId &&
          incomingVoiceSource == packet.source))
    {
        completedVoiceValid = false;
        incomingVoice = true;
        incomingVoiceId = packet.messageId;
        incomingVoiceSource = packet.source;
        incomingInfo = info;
        incomingNextSequence = 0;
        incomingTotal = static_cast<uint16_t>((info.bytes +
            PagerProtocol::VOICE_CHUNK - 1) / PagerProtocol::VOICE_CHUNK);
        incomingBytes = 0;
        setStatus("Voice incoming");
    }
    sendAck(packet);
}

void PagerService::receiveVoiceData(const PagerProtocol::Packet& packet)
{
    // Запись уже завершена, но отправитель мог не получить последний ACK.
    // Повтор любого фрагмента этой записи подтверждаем повторно, не перезаписывая её.
    if (completedVoiceValid && packet.messageId == completedVoiceId &&
        packet.source == completedVoiceSource && packet.total == completedVoiceTotal &&
        packet.sequence < completedVoiceTotal)
    {
        sendAck(packet);
        return;
    }

    if (!incomingVoice || packet.messageId != incomingVoiceId ||
        packet.source != incomingVoiceSource || packet.total != incomingTotal)
        return;

    if (packet.sequence < incomingNextSequence)
    {
        sendAck(packet);
        return;
    }
    if (packet.sequence != incomingNextSequence) return;

    const uint32_t offset = packet.sequence * PagerProtocol::VOICE_CHUNK;
    if (offset >= incomingInfo.bytes) return;
    const uint32_t expected = min(PagerProtocol::VOICE_CHUNK,
                                  incomingInfo.bytes - offset);
    if (packet.payloadLength != expected || offset + expected > sizeof(receivedVoice))
        return;

    std::memcpy(receivedVoice + offset, packet.payload, expected);
    incomingBytes += expected;
    incomingNextSequence++;

    if (incomingNextSequence >= incomingTotal)
    {
        completedVoiceValid = true;
        completedVoiceId = incomingVoiceId;
        completedVoiceSource = incomingVoiceSource;
        completedVoiceTotal = incomingTotal;
        incomingVoice = false;
        if (incomingBytes == incomingInfo.bytes &&
            PagerProtocol::crc32(receivedVoice, incomingBytes) == incomingInfo.crc32)
        {
            receivedVoiceInfo = incomingInfo;
            receivedVoiceSource = packet.source;
            voiceAvailable = true;
            setStatus("Voice received");
        }
        else
        {
            voiceAvailable = false;
            setStatus("Voice CRC error");
        }
    }
    sendAck(packet);
}

void PagerService::sendAck(const PagerProtocol::Packet& original)
{
    PagerProtocol::Packet ack;
    ack.type = PagerProtocol::Type::Ack;
    ack.source = settings.value.myId;
    ack.destination = original.source;
    ack.messageId = original.messageId;
    ack.sequence = original.sequence;
    ack.total = original.total;
    ack.payloadLength = 1;
    ack.payload[0] = static_cast<uint8_t>(original.type);

    uint8_t bytes[PagerProtocol::MAX_PACKET];
    uint32_t length = 0;
    if (PagerProtocol::encode(ack, bytes, sizeof(bytes), length) &&
        radio.transmit(bytes, length)) txPacketCount++;
}

bool PagerService::beginWalkie()
{
    if (!radioReady || outgoing.active || walkieActive) return false;
    walkieActive = true;
    walkieTalking = false;
    liveTxPending = false;
    incomingVoice = false; // узкий быстрый режим несовместим с приёмом VoiceData
    clearLiveRx();
    settingsSignature = 0xFFFFFFFFUL;
    if (!applySettings())
    {
        walkieActive = false;
        settingsSignature = 0xFFFFFFFFUL;
        applySettings();
        return false;
    }
    setStatus("Walkie ready");
    return true;
}

void PagerService::endWalkie()
{
    if (!walkieActive) return;
    walkieTalking = false;
    walkieActive = false;
    liveTxPending = false;
    clearLiveRx();
    settingsSignature = 0xFFFFFFFFUL;
    applySettings();
    setStatus("Radio ready");
}

void PagerService::setWalkieTalk(bool talk)
{
    if (!walkieActive || walkieTalking == talk) return;
    walkieTalking = talk;
    liveTxPending = false;
    clearLiveRx();

    if (talk)
    {
        liveTxMessageId = nextMessageId++;
        if (nextMessageId == 0) nextMessageId = 1;
        liveTxSequence = 0;
        liveTxFrames = 0;
        setStatus("Walkie TX");
    }
    else
    {
        if (!radio.isTransmitting()) radio.startReceive();
        setStatus("Walkie RX");
    }
}

bool PagerService::queueWalkieAudio(const uint8_t* data, uint8_t frames)
{
    if (!walkieActive || !walkieTalking || liveTxPending || data == nullptr ||
        frames == 0 || frames > LIVE_FRAMES_PER_PACKET) return false;
    std::memcpy(liveTxData, data, frames * PagerProtocol::VOICE_BYTES_PER_FRAME);
    liveTxFrames = frames;
    liveTxPending = true;
    return true;
}

void PagerService::processWalkieTx()
{
    if (!walkieActive || !walkieTalking || !liveTxPending || radio.isTransmitting())
        return;

    PagerProtocol::Packet packet = {};
    packet.type = PagerProtocol::Type::LiveAudio;
    packet.source = settings.value.myId;
    packet.destination = settings.value.peerId;
    packet.messageId = liveTxMessageId;
    packet.sequence = liveTxSequence;
    packet.total = 0;
    packet.payloadLength = static_cast<uint8_t>(1 +
        liveTxFrames * PagerProtocol::VOICE_BYTES_PER_FRAME);
    packet.payload[0] = liveTxFrames;
    std::memcpy(packet.payload + 1, liveTxData,
                liveTxFrames * PagerProtocol::VOICE_BYTES_PER_FRAME);

    uint8_t bytes[PagerProtocol::MAX_PACKET];
    uint32_t length = 0;
    if (PagerProtocol::encode(packet, bytes, sizeof(bytes), length) &&
        radio.transmit(bytes, length))
    {
        liveTxPending = false;
        liveTxSequence++;
        txPacketCount++;
    }
}

void PagerService::receiveWalkie(const PagerProtocol::Packet& packet, int16_t rssi)
{
    if (!walkieActive || walkieTalking || packet.total != 0 ||
        packet.payloadLength < 1 + PagerProtocol::VOICE_BYTES_PER_FRAME) return;

    const uint8_t frames = packet.payload[0];
    if (frames == 0 || frames > LIVE_FRAMES_PER_PACKET ||
        packet.payloadLength != 1 + frames * PagerProtocol::VOICE_BYTES_PER_FRAME)
        return;

    const bool newSession = !liveRxHaveSession ||
        liveRxMessageId != packet.messageId;
    if (newSession)
    {
        clearLiveRx();
        liveRxHaveSession = true;
        liveRxMessageId = packet.messageId;
        liveRxLost = 0;
    }
    else
    {
        const uint16_t delta = static_cast<uint16_t>(
            packet.sequence - liveRxLastSequence);
        if (delta == 0 || delta >= 0x8000U) return; // повтор или старый пакет
        if (delta > 1) liveRxLost += delta - 1;
    }

    liveRxLastSequence = packet.sequence;
    liveRxLastSeen = HAL_GetTick();
    liveRxRssi = rssi;

    const uint32_t next = (liveRxHead + 1) % LIVE_QUEUE_SIZE;
    if (next == liveRxTail)
    {
        liveRxDropped++;
        return;
    }

    LiveBlock& block = liveRxQueue[liveRxHead];
    block.frames = frames;
    block.newSession = newSession;
    std::memcpy(block.data, packet.payload + 1,
                frames * PagerProtocol::VOICE_BYTES_PER_FRAME);
    liveRxHead = next;
}

bool PagerService::readWalkieAudio(uint8_t* data, uint8_t& frames, bool& newSession)
{
    if (data == nullptr || liveRxTail == liveRxHead) return false;
    LiveBlock& block = liveRxQueue[liveRxTail];
    frames = block.frames;
    newSession = block.newSession;
    std::memcpy(data, block.data, frames * PagerProtocol::VOICE_BYTES_PER_FRAME);
    liveRxTail = (liveRxTail + 1) % LIVE_QUEUE_SIZE;
    return true;
}

void PagerService::clearLiveRx()
{
    liveRxHead = liveRxTail = 0;
    liveRxHaveSession = false;
    liveRxLastSeen = 0;
}

const PagerService::TextMessage* PagerService::textAt(uint32_t newestFirst) const
{
    if (newestFirst >= textCountValue) return nullptr;
    const uint32_t index = (textHead + TEXT_INBOX_SIZE - 1 - newestFirst) % TEXT_INBOX_SIZE;
    return &textInbox[index];
}

uint32_t PagerService::outgoingProgress() const
{
    if (!outgoing.active || !outgoing.voice) return 0;
    if (outgoing.startPhase) return 0;
    return outgoing.sequence * 100 / outgoing.total;
}

uint32_t PagerService::incomingProgress() const
{
    if (!incomingVoice || incomingTotal == 0) return voiceAvailable ? 100 : 0;
    return incomingNextSequence * 100 / incomingTotal;
}

void PagerService::setStatus(const char* text)
{
    std::snprintf(statusText, sizeof(statusText), "%s", text);
}
