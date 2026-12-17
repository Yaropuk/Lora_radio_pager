#pragma once

#include <cstddef>
#include <cstdint>

namespace PagerProtocol
{
    constexpr uint8_t VERSION = 1;
    constexpr uint32_t HEADER_SIZE = 13;
    constexpr uint32_t CRC_SIZE = 2;
    constexpr uint32_t MAX_PAYLOAD = 96;
    constexpr uint32_t MAX_PACKET = HEADER_SIZE + MAX_PAYLOAD + CRC_SIZE;
    constexpr uint32_t MAX_TEXT = 80;
    constexpr uint32_t VOICE_CHUNK = 96;
    constexpr uint32_t MAX_VOICE_FRAMES = 1000; // 20 с, Codec2 2400
    constexpr uint32_t VOICE_BYTES_PER_FRAME = 6;
    constexpr uint32_t MAX_VOICE_BYTES = MAX_VOICE_FRAMES * VOICE_BYTES_PER_FRAME;

    enum class Type : uint8_t
    {
        Text = 1,
        VoiceStart = 2,
        VoiceData = 3,
        Ack = 4,
        LiveAudio = 5
    };

    struct Packet
    {
        Type type = Type::Text;
        uint8_t source = 0;
        uint8_t destination = 0;
        uint16_t messageId = 0;
        uint16_t sequence = 0;
        uint16_t total = 1;
        uint8_t payloadLength = 0;
        uint8_t payload[MAX_PAYLOAD] = {};
    };

    struct VoiceInfo
    {
        uint16_t frames = 0;
        uint32_t durationMs = 0;
        uint32_t bytes = 0;
        uint32_t crc32 = 0;
    };

    bool encode(const Packet& packet, uint8_t* out, uint32_t capacity,
                uint32_t& outLength);
    bool decode(const uint8_t* data, uint32_t length, Packet& out);
    uint16_t crc16(const uint8_t* data, uint32_t length);
    uint32_t crc32(const uint8_t* data, uint32_t length);
    bool encodeVoiceInfo(const VoiceInfo& info, uint8_t* out, uint32_t capacity);
    bool decodeVoiceInfo(const Packet& packet, VoiceInfo& info);
}
