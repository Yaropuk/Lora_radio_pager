#include "PagerProtocol.h"
#include <cstring>

namespace
{
    void put16(uint8_t* p, uint16_t v)
    {
        p[0] = static_cast<uint8_t>(v);
        p[1] = static_cast<uint8_t>(v >> 8);
    }
    void put32(uint8_t* p, uint32_t v)
    {
        p[0] = static_cast<uint8_t>(v);
        p[1] = static_cast<uint8_t>(v >> 8);
        p[2] = static_cast<uint8_t>(v >> 16);
        p[3] = static_cast<uint8_t>(v >> 24);
    }
    uint16_t get16(const uint8_t* p)
    {
        return static_cast<uint16_t>(p[0]) |
               static_cast<uint16_t>(p[1] << 8);
    }
    uint32_t get32(const uint8_t* p)
    {
        return static_cast<uint32_t>(p[0]) |
               (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }
}

namespace PagerProtocol
{
    uint16_t crc16(const uint8_t* data, uint32_t length)
    {
        uint16_t crc = 0xFFFF;
        for (uint32_t i = 0; i < length; i++)
        {
            crc ^= static_cast<uint16_t>(data[i]) << 8;
            for (int bit = 0; bit < 8; bit++)
                crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                     : static_cast<uint16_t>(crc << 1);
        }
        return crc;
    }

    uint32_t crc32(const uint8_t* data, uint32_t length)
    {
        uint32_t crc = 0xFFFFFFFFUL;
        for (uint32_t i = 0; i < length; i++)
        {
            crc ^= data[i];
            for (int bit = 0; bit < 8; bit++)
                crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320UL : crc >> 1;
        }
        return ~crc;
    }

    bool encode(const Packet& packet, uint8_t* out, uint32_t capacity,
                uint32_t& outLength)
    {
        if (out == nullptr || packet.payloadLength > MAX_PAYLOAD) return false;
        const uint32_t length = HEADER_SIZE + packet.payloadLength + CRC_SIZE;
        if (capacity < length) return false;

        out[0] = 'L';
        out[1] = 'P';
        out[2] = VERSION;
        out[3] = static_cast<uint8_t>(packet.type);
        out[4] = packet.source;
        out[5] = packet.destination;
        put16(out + 6, packet.messageId);
        put16(out + 8, packet.sequence);
        put16(out + 10, packet.total);
        out[12] = packet.payloadLength;
        if (packet.payloadLength)
            std::memcpy(out + HEADER_SIZE, packet.payload, packet.payloadLength);
        put16(out + length - 2, crc16(out, length - 2));
        outLength = length;
        return true;
    }

    bool decode(const uint8_t* data, uint32_t length, Packet& out)
    {
        if (data == nullptr || length < HEADER_SIZE + CRC_SIZE ||
            length > MAX_PACKET || data[0] != 'L' || data[1] != 'P' ||
            data[2] != VERSION) return false;

        const uint8_t type = data[3];
        if (type < static_cast<uint8_t>(Type::Text) ||
            type > static_cast<uint8_t>(Type::LiveAudio)) return false;
        if (data[12] > MAX_PAYLOAD || length != HEADER_SIZE + data[12] + CRC_SIZE)
            return false;
        if (get16(data + length - 2) != crc16(data, length - 2)) return false;

        out = Packet{};
        out.type = static_cast<Type>(type);
        out.source = data[4];
        out.destination = data[5];
        out.messageId = get16(data + 6);
        out.sequence = get16(data + 8);
        out.total = get16(data + 10);
        out.payloadLength = data[12];
        if (out.payloadLength)
            std::memcpy(out.payload, data + HEADER_SIZE, out.payloadLength);
        return true;
    }

    bool encodeVoiceInfo(const VoiceInfo& info, uint8_t* out, uint32_t capacity)
    {
        if (out == nullptr || capacity < 16 || info.frames == 0 ||
            info.frames > MAX_VOICE_FRAMES || info.bytes == 0 ||
            info.bytes > MAX_VOICE_BYTES) return false;
        out[0] = 1; // Codec2 2400, 8 кГц, моно
        out[1] = 0;
        put16(out + 2, info.frames);
        put32(out + 4, info.durationMs);
        put32(out + 8, info.bytes);
        put32(out + 12, info.crc32);
        return true;
    }

    bool decodeVoiceInfo(const Packet& packet, VoiceInfo& info)
    {
        if (packet.type != Type::VoiceStart || packet.payloadLength != 16 ||
            packet.payload[0] != 1) return false;
        info.frames = get16(packet.payload + 2);
        info.durationMs = get32(packet.payload + 4);
        info.bytes = get32(packet.payload + 8);
        info.crc32 = get32(packet.payload + 12);
        return info.frames > 0 && info.frames <= MAX_VOICE_FRAMES &&
               info.bytes == static_cast<uint32_t>(info.frames) * VOICE_BYTES_PER_FRAME;
    }
}
