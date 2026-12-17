/**
 * @file GameStateValidator.h
 * @brief クライアントから届いたCarUpdateパケットが物理的に妥当かをサーバー側で検証する
 * @details
 * 「1パケットごとの移動距離」で判定すると、タイマーの分解能やパケットのまとめ到着で
 * 正常なプレイヤーを誤検知します。そのため移動距離の許容量を時間経過で回復する
 * トークンバケット方式を採用し、瞬間的なブレを吸収しつつ継続的な不正のみを検出します。
 * その前に、NaN などの壊れた値と、ありえない速度を弾きます。
 */
#pragma once
#include <cstdint>
#include <chrono>
#include <vector>
#include "Connection/Packet.h"

class GameStateValidator {
public:
    GameStateValidator() : m_states(MAX_PLAYERS) {}

    /**
     * @brief CarUpdateパケットが妥当かどうかを検証する
     * @param packet 受信したCarUpdateパケット
     * @param nowMs 現在時刻(ミリ秒・単調増加クロック)
     * @return true: リレーしてよい / false: 棄却してブロードキャストしない
     */
    bool ValidateCarUpdate(const PacketCarUpdate& packet, uint64_t nowMs);

    /**
     * @brief 単調増加クロックの現在時刻をミリ秒で取得する
     * @details GetTickCount64は分解能が約15.6msあり、60FPSのパケット間隔と
     *          区別がつかないため、steady_clockを使用します。
     */
    static uint64_t NowMs();

    /**
     * @brief クライアント切断時に検証状態をリセットする
     */
    void ResetClient(uint8_t id);

private:
    struct ClientState {
        float posX = 0.0f;
        float posZ = 0.0f;
        uint64_t lastTimestampMs = 0;
        float distanceBudget = 0.0f; ///< 移動を許容できる残り距離
        int   rejectStreak = 0;      ///< 連続で棄却した回数
        bool  hasHistory = false;
    };

    // 車の理論最高速度
    // car_physics.json の max_speed(57.5) は「1フレームあたりの移動量」であり、
    // 60FPS固定のため 57.5 * 60 = 3450 units/sec が実際の上限になる
    static constexpr float MAX_SPEED_UNITS_PER_SEC = 3450.0f;

    // パケットの速度（1/60秒あたり）を秒あたりに直す係数
    static constexpr float FRAMES_PER_SEC = 60.0f;

    // ノックバックや衝突時の押し出しは最高速度を一時的に超えるため、その分の余裕
    static constexpr float TOLERANCE_MULTIPLIER = 3.0f;

    // 通信のブレでパケットがまとめて届いた場合に備えて貯めておける秒数
    static constexpr float BURST_SECONDS = 0.5f;

    // これだけ連続で棄却したら、状態がズレていると判断して同期し直す
    // （誤検知で永久に車が消え、他クライアントが待機画面から進めなくなるのを防ぐ）
    static constexpr int MAX_REJECT_STREAK = 30;

    std::vector<ClientState> m_states; ///< ID が添字（256人分なので、スタックに置かないよう vector にする）

    /**
     * @brief 速度が上限以内かを確かめる
     * @details 以前は NaN・無限大もここで弾いていた。量子化して整数で送るようにしたので、戻した値はいつも有限
     * @param values パケットから戻した車の状態
     * @return そのまま使える値なら true
     */
    static bool HasSaneVelocity(const CarStateValues& values);
};