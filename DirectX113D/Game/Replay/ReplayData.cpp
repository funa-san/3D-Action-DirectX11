#include "Game/Replay/ReplayData.h"
#include "ItemRules.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <type_traits>

namespace
{
    constexpr const char* REPLAY_DIRECTORY = "Replay"; ///< 記録を置くフォルダ

#pragma pack(push, 1)
    /// @brief ファイルの先頭
    struct FileHeader
    {
        char magic[4];           ///< "SDRP"
        uint16_t fileVersion;    ///< ファイルの形のバージョン
        uint8_t protocolVersion; ///< 記録した時の通信仕様のバージョン（パケットの形が変わったら読めない）
        uint8_t myClientId;
        uint32_t goServerMs;
        uint32_t carParamsHash;
        uint32_t rttMs;
        uint32_t frameCount;     ///< 自車の記録の数
        uint32_t packetCount;    ///< 届いたパケットの数
        uint32_t sentCount;      ///< 送ったパケットの数
        uint32_t itemEventCount; ///< アイテムの取り合いの出来事の数
    };

    /// @brief 自車の1ステップ（ファイルの中の形。bool や並びの隙間を入れず、大きさを固定する）
    struct FileFrame
    {
        int32_t timeMs;
        float posX, posY, posZ;
        float rotX, rotY, rotZ;
        float velX, velZ;
        float turn;
        uint8_t handbrake;
    };

    /// @brief パケット1つ（ファイルの中の形。届いたものも送ったものも同じ形で、時刻の意味だけが違う）
    struct FilePacket
    {
        int32_t timeMs;
        PacketCarUpdate packet;
    };

    /// @brief アイテムの取り合いの出来事1つ（ファイルの中の形）
    struct FileItemEvent
    {
        int32_t timeMs;
        uint8_t type;
        uint8_t boxId;
        uint8_t winnerId;
        uint8_t firstArrivedId;
        int32_t respawnMs;
    };

#pragma pack(pop)

    static_assert(sizeof(FileHeader) == 36, "FileHeader size mismatch.");
    static_assert(sizeof(FileFrame) == 41, "FileFrame size mismatch.");
    static_assert(sizeof(FilePacket) == 4 + sizeof(PacketCarUpdate), "FilePacket size mismatch.");
    static_assert(sizeof(FileItemEvent) == 12, "FileItemEvent size mismatch.");

    /// @brief 決まった大きさの値を、そのままのバイト列で書く
    template <typename T>
    void WriteRaw(std::ofstream& stream, const T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be written.");
        stream.write(reinterpret_cast<const char*>(&value), sizeof(T));
    }

    /// @brief 決まった大きさの値を、そのままのバイト列で読む
    template <typename T>
    bool ReadRaw(std::ifstream& stream, T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be read.");
        stream.read(reinterpret_cast<char*>(&value), sizeof(T));
        return static_cast<bool>(stream);
    }
}

int32_t ReplayData::GetStartMs() const
{
    // 3種類の記録それぞれの最初の時刻のうち、一番早いもの
    int32_t startMs = 0;
    bool hasValue = false;
    const auto take = [&](int32_t timeMs)
        {
            startMs = hasValue ? (std::min)(startMs, timeMs) : timeMs;
            hasValue = true;
        };

    if (!localFrames.empty()) take(localFrames.front().timeMs);
    if (!packets.empty()) take(packets.front().receivedMs);
    if (!sentPackets.empty()) take(sentPackets.front().sentMs);
    return startMs;
}

int32_t ReplayData::GetEndMs() const
{
    int32_t endMs = 0;
    if (!localFrames.empty()) endMs = (std::max)(endMs, localFrames.back().timeMs);
    if (!packets.empty()) endMs = (std::max)(endMs, packets.back().receivedMs);
    if (!sentPackets.empty()) endMs = (std::max)(endMs, sentPackets.back().sentMs);
    if (!itemEvents.empty()) endMs = (std::max)(endMs, itemEvents.back().timeMs);
    return endMs;
}

bool ReplayData::SaveToFile(const std::string& path) const
{
    std::ofstream stream(path, std::ios::binary);
    if (!stream) return false;

    FileHeader header{};
    std::copy(std::begin(MAGIC), std::end(MAGIC), header.magic);
    header.fileVersion = FILE_VERSION;
    header.protocolVersion = PROTOCOL_VERSION;
    header.myClientId = myClientId;
    header.goServerMs = goServerMs;
    header.carParamsHash = carParamsHash;
    header.rttMs = rttMs;
    header.frameCount = static_cast<uint32_t>(localFrames.size());
    header.packetCount = static_cast<uint32_t>(packets.size());
    header.sentCount = static_cast<uint32_t>(sentPackets.size());
    header.itemEventCount = static_cast<uint32_t>(itemEvents.size());
    WriteRaw(stream, header);

    for (const ReplayCarFrame& frame : localFrames)
    {
        const FileFrame record = {
            frame.timeMs,
            frame.posX, frame.posY, frame.posZ,
            frame.rotX, frame.rotY, frame.rotZ,
            frame.velX, frame.velZ,
            frame.turn,
            static_cast<uint8_t>(frame.handbrake ? 1 : 0) };
        WriteRaw(stream, record);
    }

    for (const ReplayPacket& packet : packets)
    {
        WriteRaw(stream, FilePacket{ packet.receivedMs, packet.packet });
    }

    for (const ReplaySentPacket& packet : sentPackets)
    {
        WriteRaw(stream, FilePacket{ packet.sentMs, packet.packet });
    }

    for (const ReplayItemEvent& itemEvent : itemEvents)
    {
        WriteRaw(stream, FileItemEvent{
            itemEvent.timeMs, static_cast<uint8_t>(itemEvent.type), itemEvent.boxId,
            itemEvent.winnerId, itemEvent.firstArrivedId, itemEvent.respawnMs });
    }

    return static_cast<bool>(stream);
}

std::optional<ReplayData> ReplayData::LoadFromFile(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return std::nullopt;

    FileHeader header{};
    if (!ReadRaw(stream, header)) return std::nullopt;

    // このゲームの記録で、今と同じ形のものだけ読む（パケットの形が変わっていたら、中身を正しく読めない）
    if (!std::equal(std::begin(MAGIC), std::end(MAGIC), header.magic)) return std::nullopt;
    if (header.fileVersion != FILE_VERSION) return std::nullopt;
    if (header.protocolVersion != PROTOCOL_VERSION) return std::nullopt;
    if (header.frameCount > MAX_RECORDS || header.packetCount > MAX_RECORDS || header.sentCount > MAX_RECORDS ||
        header.itemEventCount > MAX_RECORDS)
    {
        return std::nullopt;
    }

    ReplayData data;
    data.myClientId = header.myClientId;
    data.goServerMs = header.goServerMs;
    data.carParamsHash = header.carParamsHash;
    data.rttMs = header.rttMs;

    data.localFrames.reserve(header.frameCount);
    for (uint32_t i = 0; i < header.frameCount; ++i)
    {
        FileFrame record{};
        if (!ReadRaw(stream, record)) return std::nullopt;

        ReplayCarFrame frame;
        frame.timeMs = record.timeMs;
        frame.posX = record.posX; frame.posY = record.posY; frame.posZ = record.posZ;
        frame.rotX = record.rotX; frame.rotY = record.rotY; frame.rotZ = record.rotZ;
        frame.velX = record.velX; frame.velZ = record.velZ;
        frame.turn = record.turn;
        frame.handbrake = (record.handbrake != 0);
        data.localFrames.push_back(frame);
    }

    data.packets.reserve(header.packetCount);
    for (uint32_t i = 0; i < header.packetCount; ++i)
    {
        FilePacket record{};
        if (!ReadRaw(stream, record)) return std::nullopt;
        data.packets.push_back({ record.timeMs, record.packet });
    }

    data.sentPackets.reserve(header.sentCount);
    for (uint32_t i = 0; i < header.sentCount; ++i)
    {
        FilePacket record{};
        if (!ReadRaw(stream, record)) return std::nullopt;
        data.sentPackets.push_back({ record.timeMs, record.packet });
    }

    data.itemEvents.reserve(header.itemEventCount);
    for (uint32_t i = 0; i < header.itemEventCount; ++i)
    {
        FileItemEvent record{};
        if (!ReadRaw(stream, record)) return std::nullopt;

        // 種類と箱の番号は、知らない値なら読まない（壊れたファイルで、ない箱を指さないように）
        if (record.type > static_cast<uint8_t>(ReplayItemEventType::Result)) return std::nullopt;
        if (record.boxId >= ITEM_BOX_COUNT) return std::nullopt;

        ReplayItemEvent itemEvent;
        itemEvent.timeMs = record.timeMs;
        itemEvent.type = static_cast<ReplayItemEventType>(record.type);
        itemEvent.boxId = record.boxId;
        itemEvent.winnerId = record.winnerId;
        itemEvent.firstArrivedId = record.firstArrivedId;
        itemEvent.respawnMs = record.respawnMs;
        data.itemEvents.push_back(itemEvent);
    }

    return data;
}

std::string ReplayData::MakeNewFilePath()
{
    std::error_code error;
    std::filesystem::create_directories(REPLAY_DIRECTORY, error);

    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);

    std::ostringstream stream;
    stream << REPLAY_DIRECTORY << "/replay_" << std::put_time(&local, "%Y%m%d_%H%M%S") << ".sdrp";
    return stream.str();
}