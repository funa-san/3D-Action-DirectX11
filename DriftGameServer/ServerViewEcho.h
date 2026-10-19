/**
 * @file ServerViewEcho.h
 * @brief サーバーが見ている車の状態を、送った本人に返す（カウンターストライクの「サーバーの当たり判定を表示」と同じ考え方）
 * @details
 * サーバーは物理を回さないので、「サーバーから見た車」は最後に受け付けた CarUpdate そのもの。
 * それを本人に返すと、本人の画面で「自分の車がサーバーにどれだけ遅れて見えているか」と「検証で弾かれていないか」が見える。
 * 返すのは 10Hz に間引くが、受け付けた／弾いたが変わった時はすぐ返す（弾かれた瞬間を見せるため）。
 * ソケットは知らない（返すパケットを作るだけ。送るのは UdpRelay）
 */
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include "Packet.h"

class ServerViewEcho
{
public:
    static constexpr uint64_t ECHO_INTERVAL_MS = 100; ///< 返す間隔（10Hz。重ねて見るだけなので、送る 30Hz より粗くてよい）

    /**
     * @brief 届いた CarUpdate の検証結果を覚え、本人へ返すパケットがあれば作る
     * @param update 届いた状態（受け付けた時だけ、サーバーが持つ状態として覚える）
     * @param isAccepted 検証で受け付けたか
     * @param nowMs 今の時刻（サーバー時計）
     * @return 今返すパケット（まだ一度も受け付けていない・間隔が来ていない時は nullopt）
     */
    std::optional<PacketServerEcho> OnCarUpdate(const PacketCarUpdate& update, bool isAccepted, uint64_t nowMs);

    /// @brief 切断した人の記録を消す
    void Forget(uint8_t id);

private:
    /// @brief 1人分の記録
    struct ClientEcho
    {
        PacketCarUpdate held{};       ///< サーバーが持っている状態（最後に受け付けたもの）
        uint32_t heldReceivedMs = 0;  ///< それを受け取った時刻
        bool hasHeld = false;         ///< 一度でも受け付けたか
        bool hasSent = false;         ///< 一度でも返したか
        bool lastSentAccepted = true; ///< 最後に返した「受け付けたか」
        uint64_t lastSentMs = 0;      ///< 最後に返した時刻
    };

    std::array<ClientEcho, MAX_PLAYERS> m_clients{};
};