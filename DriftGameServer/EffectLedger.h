/**
 * @file EffectLedger.h
 * @brief 車が申告する「ダッシュ中」「スピン中」を、サーバーが知っているアイテムの結果と突き合わせる（通信を知らない）
 * @details
 * 車の物理はダッシュ（最高速 1.3 倍・加速 2 倍）とスピンを、車が送る操作のフラグで計算する。
 * フラグを信じると「ダッシュを持っていないのにダッシュし続ける」ずるが通るので、サーバーが認めた分だけを計算し直しに使う。
 *
 * - ダッシュ：箱から出たダッシュ（サーバーが決めて配った）を1つ持っている時だけ、1回・BOOST_DURATION_MS まで認める。
 *   使った知らせは来ないので、フラグが立った最初のパケットを「使った」とみなして、持ち物を消す
 * - スピン：オイルを踏んだ知らせを受け付けた時刻から OIL_SPIN_MS の間だけ認める。
 *   踏んだ知らせは RUDP で届くので、車の状態より遅れて届くことがある。なので「認めない」ではなく「まだ確かめられない」を返す
 *
 * 時刻はどれもサーバー時計の下位 32bit（パケットと同じ）。差で比べるので、一周しても正しい
 */
#pragma once
#include <array>
#include <cstdint>
#include "ItemRules.h"
#include "Packet.h"

class EffectLedger
{
public:
    /// @brief ダッシュの長さに足す余裕（送る間隔 33ms と時計合わせの誤差。最初のパケットが落ちて、使い始めが遅く見えた分も含む）
    static constexpr uint32_t BOOST_TOLERANCE_MS = 150;
    /// @brief スピンの長さに足す余裕（踏んだ時刻の申告の誤差。オイルの判定と同じ）
    static constexpr uint32_t SPIN_TOLERANCE_MS = OIL_HIT_TIME_TOLERANCE_MS;

    /// @brief 1件のパケットの申告をどう扱うか
    struct Check
    {
        bool boostAllowed = true;   ///< ダッシュのフラグを計算し直しに使ってよいか（立っていなければ true）
        bool boostStarted = false;  ///< このパケットで、持っていたダッシュを使い始めたとみなした
        bool boostDenied = false;   ///< ダッシュのフラグが立っているのに、認められる分が無い
        bool spinConfirmed = true;  ///< スピンのフラグを確かめられたか（立っていなければ true）
    };

    /// @brief 箱から出たアイテムを覚える（ダッシュなら持ち物にする。オイルなら、持っていたダッシュは上書きされて無くなる）
    void GrantItem(uint8_t clientId, ItemKind kind);

    /// @brief オイルを踏んだ知らせを受け付けた（その時刻から、スピンを認める）
    void ConfirmSpin(uint8_t clientId, uint32_t hitMs);

    /**
     * @brief 届いた車の状態の、ダッシュとスピンのフラグを確かめる（届いた順に、古いものを除いて呼ぶ）
     * @param clientId 送った人
     * @param stateTimeMs その状態を計算した時刻（サーバー時計）
     * @param isBoosting ダッシュのフラグ
     * @param isSpinning スピンのフラグ
     */
    Check Inspect(uint8_t clientId, uint32_t stateTimeMs, bool isBoosting, bool isSpinning);

    /// @brief その時刻のスピンを確かめられるか（踏んだ知らせを受け付けていて、その時刻がスピンの間か）
    bool IsSpinConfirmed(uint8_t clientId, uint32_t stateTimeMs) const
    {
        const ClientEffects& effects = m_clients[clientId];
        return effects.hasSpin && IsWithin(stateTimeMs, effects.spinHitMs, OIL_SPIN_MS, SPIN_TOLERANCE_MS);
    }

    /// @brief 1人分を消す（レースの始まり・切断の時）
    void ResetClient(uint8_t clientId) { m_clients[clientId] = ClientEffects{}; }

    /// @brief ダッシュを持っているか（テスト・ログ用）
    bool HasDash(uint8_t clientId) const { return m_clients[clientId].hasDash; }

private:
    struct ClientEffects
    {
        bool hasDash = false;        ///< 使っていないダッシュを持っている
        bool hasBoost = false;       ///< ダッシュを使ったことがある（boostStartMs が意味を持つ）
        uint32_t boostStartMs = 0;   ///< 最後に使い始めた時刻
        bool hasSpin = false;        ///< オイルを踏んだことがある（spinHitMs が意味を持つ）
        uint32_t spinHitMs = 0;      ///< 最後に踏んだ時刻
    };

    std::array<ClientEffects, MAX_PLAYERS> m_clients;

    /// @brief 時刻 t が、start から [-before, length + after] の間か（32bit で一周するので差で比べる）
    static bool IsWithin(uint32_t t, uint32_t start, uint32_t length, uint32_t tolerance);
};
