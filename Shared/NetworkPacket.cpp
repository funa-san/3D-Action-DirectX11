#include "NetworkPacket.h"

#include <algorithm>
#include <cmath>

int8_t EncodeInputAxis(float value)
{
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    return static_cast<int8_t>(std::lround(clamped * INPUT_AXIS_SCALE));
}

float DecodeInputAxis(int8_t value)
{
    return std::clamp(static_cast<float>(value) / INPUT_AXIS_SCALE, -1.0f, 1.0f);
}

int16_t QuantizeToInt16(float value, float step)
{
    if (!std::isfinite(value)) return 0;
    const float steps = std::clamp(value / step, -32767.0f, 32767.0f);
    return static_cast<int16_t>(std::lround(steps));
}

float DequantizeFromInt16(int16_t steps, float step)
{
    return static_cast<float>(steps) * step;
}

int16_t QuantizeAngleDeg(float degrees)
{
    if (!std::isfinite(degrees)) return 0;

    float wrapped = std::fmod(degrees, 360.0f); // -360〜360
    if (wrapped >= 180.0f) wrapped -= 360.0f;
    else if (wrapped < -180.0f) wrapped += 360.0f;

    long steps = std::lround(wrapped / CAR_ANGLE_STEP); // -32768〜32768
    if (steps > 32767) steps -= 65536;                  // 180度は -180度と同じ向き
    return static_cast<int16_t>(steps);
}

float DequantizeAngleDeg(int16_t steps)
{
    return static_cast<float>(steps) * CAR_ANGLE_STEP;
}

int16_t QuantizeRaceProgress(float laps)
{
    if (!std::isfinite(laps)) return 0;
    const float steps = std::clamp(std::floor(laps / RACE_PROGRESS_STEP), -32768.0f, 32767.0f);
    return static_cast<int16_t>(steps);
}

float DequantizeRaceProgress(int16_t steps)
{
    return static_cast<float>(steps) * RACE_PROGRESS_STEP;
}

QuantizedCarState QuantizeCarState(const CarStateValues& values)
{
    QuantizedCarState q;
    q.posX = QuantizeToInt16(values.posX, CAR_POSITION_STEP);
    q.posY = QuantizeToInt16(values.posY, CAR_HEIGHT_STEP);
    q.posZ = QuantizeToInt16(values.posZ, CAR_POSITION_STEP);
    q.rotX = QuantizeAngleDeg(values.rotX);
    q.rotY = QuantizeAngleDeg(values.rotY);
    q.rotZ = QuantizeAngleDeg(values.rotZ);
    q.velX = QuantizeToInt16(values.velX, CAR_VELOCITY_STEP);
    q.velZ = QuantizeToInt16(values.velZ, CAR_VELOCITY_STEP);
    q.raceProgress = QuantizeRaceProgress(values.raceProgress);
    return q;
}

CarStateValues DequantizeCarState(const QuantizedCarState& q)
{
    CarStateValues values;
    values.posX = DequantizeFromInt16(q.posX, CAR_POSITION_STEP);
    values.posY = DequantizeFromInt16(q.posY, CAR_HEIGHT_STEP);
    values.posZ = DequantizeFromInt16(q.posZ, CAR_POSITION_STEP);
    values.rotX = DequantizeAngleDeg(q.rotX);
    values.rotY = DequantizeAngleDeg(q.rotY);
    values.rotZ = DequantizeAngleDeg(q.rotZ);
    values.velX = DequantizeFromInt16(q.velX, CAR_VELOCITY_STEP);
    values.velZ = DequantizeFromInt16(q.velZ, CAR_VELOCITY_STEP);
    values.raceProgress = DequantizeRaceProgress(q.raceProgress);
    return values;
}

std::vector<char> BuildServerLogPacket(std::string_view text)
{
    // UTF-8 の文字の途中で切らないよう、続きのバイト（10xxxxxx）の前まで戻す
    size_t length = (std::min)(text.size(), MAX_SERVER_LOG_TEXT);
    while (length < text.size() && length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80)
    {
        --length;
    }

    const PacketHeader header = { PacketType::ServerLog, 0, static_cast<uint16_t>(sizeof(PacketHeader) + length) };
    std::vector<char> packet(sizeof(PacketHeader) + length);
    std::memcpy(packet.data(), &header, sizeof(PacketHeader));
    if (length > 0) std::memcpy(packet.data() + sizeof(PacketHeader), text.data(), length);
    return packet;
}

std::optional<std::string> ParseServerLogPacket(const char* data, size_t size)
{
    PacketHeader header;
    if (!TryParsePacket(data, size, header)) return std::nullopt;
    if (header.type != PacketType::ServerLog || header.packetSize != size) return std::nullopt;

    const size_t length = size - sizeof(PacketHeader);
    if (length > MAX_SERVER_LOG_TEXT) return std::nullopt;

    // 制御文字は表示が崩れないよう ? にする
    std::string text(data + sizeof(PacketHeader), length);
    for (char& ch : text)
    {
        const unsigned char code = static_cast<unsigned char>(ch);
        if (code < 0x20 || code == 0x7F) ch = '?';
    }
    return text;
}

std::vector<char> BuildReliablePacket(uint8_t clientId, PacketReliable head, const char* payload, size_t payloadSize)
{
    const size_t size = sizeof(PacketReliable) + payloadSize;
    head.header = { PacketType::Reliable, clientId, static_cast<uint16_t>(size) };
    head.sessionToken = NO_SESSION_TOKEN;

    std::vector<char> packet(size);
    std::memcpy(packet.data(), &head, sizeof(PacketReliable));
    if (payloadSize > 0) std::memcpy(packet.data() + sizeof(PacketReliable), payload, payloadSize);
    return packet;
}

bool ParseReliablePacket(const char* data, size_t size, PacketReliable& head, size_t& payloadOffset, size_t& payloadSize)
{
    if (!TryParsePacket(data, size, head)) return false;
    if (head.header.type != PacketType::Reliable || head.header.packetSize != size) return false;

    payloadOffset = sizeof(PacketReliable);
    payloadSize = size - sizeof(PacketReliable);
    if (payloadSize > MAX_RELIABLE_PAYLOAD) return false;

    // 知らせがあるはずなのに無い・無いはずなのにある、は壊れている
    const bool hasMessage = (head.flags & RELIABLE_HAS_MESSAGE) != 0;
    if (hasMessage != (payloadSize > 0)) return false;
    if (!hasMessage) return true;

    // 中の知らせも、ヘッダーの長さと実際の長さが合うこと（TCP で届いた時と同じ形で渡すため）
    PacketHeader inner;
    if (!TryParsePacket(data + payloadOffset, payloadSize, inner)) return false;
    return inner.packetSize == payloadSize;
}

bool IsAllowedOverReliable(PacketType type)
{
    switch (type)
    {
    case PacketType::ItemClaim:
    case PacketType::ItemResult:
    case PacketType::OilPlace:
    case PacketType::OilPlaced:
    case PacketType::OilHit:
        return true;
    default:
        return false;
    }
}
