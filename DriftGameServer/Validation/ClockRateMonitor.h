/**
 * @file ClockRateMonitor.h
 * @brief クライアントの時計の進む速さ（クロックレート）を測る
 * @details
 * Ping に入っているクライアントの送信時刻と、サーバーが受け取った時刻を比べ続ける。
 * 時計が 5% 速い PC では、サーバーの1秒の間にクライアントの時刻が1.05秒進む。
 * 普通の PC の時計の差は数十 ppm（0.00x%）、時計を速めるチート（スピードハック）は数% なので、桁で見分けられる。
 * 届くまでの遅れの揺れを除くため、比べる両端には「遅れが一番小さかった Ping」を使う（ClockSync と同じ考え方）。
 * ソケットも時計も知らない。時刻はすべて引数でもらうので、速い時計をテストプログラムで再現して確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
#include "Connection/Packet.h"

class ClockRateMonitor
{
public:
    /// これより速い・遅いと疑う（0.5%。普通の PC の差は 0.01% ほど、測り始め20秒のぶれも 0.03% ほどなので、それより十分大きい）
    static constexpr double SUSPICIOUS_RATE = 0.005;

    /**
     * @brief Ping を1件記録する
     * @param id 送り主のID
     * @param clientTimeMs クライアントが送った時刻（クライアントの時計）
     * @param serverNowMs サーバーが受け取った時刻
     */
    void OnPing(uint8_t id, uint32_t clientTimeMs, uint64_t serverNowMs);

    /**
     * @brief 時計の進む速さのずれを求める
     * @param id クライアントのID
     * @return 0.05 なら5%速い、-0.01 なら1%遅い。測った時間がまだ短ければ空
     */
    std::optional<double> GetRateError(uint8_t id) const;

    /**
     * @brief 切断した人の記録を消す
     * @param id 切断した人のID
     */
    void ResetClient(uint8_t id) { m_states[id] = ClientState{}; }

private:
    static constexpr int BASE_SAMPLE_COUNT = 8;       ///< 基準を選ぶ、最初の Ping の数
    static constexpr int RECENT_SAMPLE_COUNT = 8;     ///< 今の側を選ぶ、直近の Ping の数（同期後は0.5秒ごとなので約4秒分）
    static constexpr uint64_t MIN_MEASURE_MS = 20000; ///< これより短い間では速さを出さない（遅れの揺れが結果に大きく効くため）

    /// @brief Ping 1件の時刻
    struct Sample
    {
        uint32_t clientMs = 0; ///< クライアントが送った時刻（32bit で一周するので、差で使う）
        uint64_t serverMs = 0; ///< サーバーが受け取った時刻
    };

    /// @brief クライアント1人分の記録
    struct ClientState
    {
        int baseCount = 0;                                ///< 基準の候補にした Ping の数
        Sample base;                                      ///< 基準（最初の数件のうち、遅れが一番小さかったもの）
        std::array<Sample, RECENT_SAMPLE_COUNT> recent{}; ///< 直近の Ping（古いものから上書きする）
        int recentCount = 0;                              ///< 直近の Ping の数
        int recentNext = 0;                               ///< 次に書き込む位置
    };

    std::vector<ClientState> m_states = std::vector<ClientState>(MAX_PLAYERS); ///< IDを添字にする（uint8_t なので範囲外にならない。256人分なので、スタックに置かないよう vector にする）

    /**
     * @brief a の方が b より早く届いたか（遅れが小さいか）
     * @details 2つの時計の差は分からないが、「受け取った時刻 − 送った時刻」の大小なら比べられる
     */
    static bool HasLessDelay(const Sample& a, const Sample& b);
};