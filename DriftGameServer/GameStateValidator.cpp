#include "GameStateValidator.h"
#include <cmath>
#include <algorithm>

uint64_t GameStateValidator::NowMs()
{
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

void GameStateValidator::ResetClient(uint8_t id)
{
    m_states[id] = ClientState{};
}

bool GameStateValidator::ValidateCarUpdate(const PacketCarUpdate& packet, uint64_t nowMs)
{
    // 壊れた値は、履歴に触れる前に弾く（NaN を基準の位置として覚えると、以後の判定がすべて素通りになる）
    if (!HasSaneValues(packet)) return false;

    ClientState& state = m_states[packet.header.clientId];

    // 初回受信時は比較対象がないため、そのまま受理して履歴を記録するだけ
    if (!state.hasHistory)
    {
        state.posX = packet.posX;
        state.posZ = packet.posZ;
        state.lastTimestampMs = nowMs;
        state.distanceBudget = MAX_SPEED_UNITS_PER_SEC * TOLERANCE_MULTIPLIER * BURST_SECONDS;
        state.rejectStreak = 0;
        state.hasHistory = true;
        return true;
    }

    // 経過時間に応じて移動可能な距離を回復させる
    const uint64_t elapsedMs = (nowMs > state.lastTimestampMs) ? (nowMs - state.lastTimestampMs) : 0;
    const float elapsedSec = static_cast<float>(elapsedMs) / 1000.0f;

    const float refillRate = MAX_SPEED_UNITS_PER_SEC * TOLERANCE_MULTIPLIER;
    const float budgetCap = refillRate * BURST_SECONDS;

    state.distanceBudget = std::min(state.distanceBudget + refillRate * elapsedSec, budgetCap);
    state.lastTimestampMs = nowMs;

    // 車はXZ平面を走るため、高さ(Y)ではなくZを使って水平距離を求める
    const float dx = packet.posX - state.posX;
    const float dz = packet.posZ - state.posZ;
    const float distance = std::sqrt(dx * dx + dz * dz);

    // 残り許容距離を超えていたら不正な移動とみなす
    if (distance > state.distanceBudget)
    {
        state.rejectStreak++;

        // 棄却が続く場合、サーバー側の基準座標が実際とズレている可能性が高い
        // 棄却し続けると他クライアントが待機画面から進めなくなるため、強制的に同期し直す
        if (state.rejectStreak >= MAX_REJECT_STREAK)
        {
            state.posX = packet.posX;
            state.posZ = packet.posZ;
            state.distanceBudget = budgetCap;
            state.rejectStreak = 0;
            return true;
        }
        return false;
    }

    // 妥当な移動だったので、使った分を消費して座標を更新する
    state.distanceBudget -= distance;
    state.posX = packet.posX;
    state.posZ = packet.posZ;
    state.rejectStreak = 0;
    return true;
}

bool GameStateValidator::HasSaneValues(const PacketCarUpdate& packet)
{
    // NaN と無限大を弾く（受け手の表示や順位の並べ替えも壊すため、中継もしない）
    const float values[] = {
        packet.posX, packet.posY, packet.posZ,
        packet.rotX, packet.rotY, packet.rotZ,
        packet.velX, packet.velZ,
        packet.raceProgress,
    };
    for (const float value : values)
    {
        if (!std::isfinite(value)) return false;
    }

    // 受け手はこの速度で先読みするので、位置が正しくても速度を偽れば他人の画面で車を飛ばせる
    // 上限は移動量の判定と同じ（最高速度 × 衝突の余裕）
    const float speedPerSec = std::hypot(packet.velX, packet.velZ) * FRAMES_PER_SEC;
    return speedPerSec <= MAX_SPEED_UNITS_PER_SEC * TOLERANCE_MULTIPLIER;
}