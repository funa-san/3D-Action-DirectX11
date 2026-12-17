/**
 * @file OilRegistry.h
 * @brief 1部屋分の「誰が何を持っているか」と、置かれたオイル（サーバーの判定。通信を知らない）
 * @details
 * - 箱を取った人に何が出るかを、ここで1回だけ決める（運はゲームの楽しさだが、サイコロはサーバーで振る）
 * - オイルを置いた知らせは、オイルを持っている人の分だけ受け付ける（持っていないのに置く、を弾く）
 * - 踏んだかは踏んだ本人の画面で決める。サーバーは「そのオイルがあり、その時刻に効いていたか」だけを確かめる
 * 時刻はサーバー時計の下位 32bit（パケットと同じ）。差で比べるので、一周しても正しい
 */
#pragma once
#include <cstdint>
#include <optional>
#include <random>
#include <unordered_map>
#include <vector>
#include "Connection/Packet.h"

/// @brief 置かれたオイル1つ
struct OilRecord
{
    uint16_t oilId = 0;
    uint8_t ownerId = 0;
    uint32_t activeMs = 0;          ///< 効き始める時刻（サーバー時計）
    uint32_t expireMs = 0;          ///< 消える時刻（サーバー時計）
    std::vector<uint8_t> hitBy;     ///< もう踏んだ人（1つのオイルで滑るのは1人1回）
};

/// @brief 踏んだという知らせをどう扱ったか
enum class OilHitStatus
{
    Accepted,   ///< 受け付けた（部屋の全員に知らせる）
    UnknownOil, ///< そのオイルは無い（もう消えた・番号がおかしい）
    NotActive,  ///< その時刻には効いていない（効き始める前・消えた後）
    AlreadyHit, ///< その人はもうこのオイルで滑っている
};

class OilRegistry
{
public:
    /**
     * @param seed サイコロの種（テストで結果を決めるため。ふだんは毎回違う値）
     */
    explicit OilRegistry(uint32_t seed = std::random_device{}()) : m_dice(seed) {}

    /// @brief レースの始めに、持ち物とオイルを全部消す
    void Reset();

    /**
     * @brief 箱を取った人に何が出るかを決め、持ち物として覚える
     * @param clientId 取った人
     * @return 出たアイテム
     */
    ItemKind GiveItem(uint8_t clientId);

    /**
     * @brief オイルを置いた知らせを受け付ける（オイルを持っていた時だけ。持ち物は無くなる）
     * @param ownerId 置いた人
     * @param placeMs 置いた時刻（申告。遅すぎる・未来の時刻は、受け取った時刻の近くに寄せる）
     * @param nowMs 受け取った時刻
     * @return 置いたオイル（持っていなければ nullopt）
     */
    std::optional<OilRecord> Place(uint8_t ownerId, uint32_t placeMs, uint32_t nowMs);

    /**
     * @brief 踏んだという知らせを確かめる
     * @param victimId 踏んだ人
     * @param oilId 踏んだオイル
     * @param hitMs 踏んだ時刻（申告）
     */
    OilHitStatus Hit(uint8_t victimId, uint16_t oilId, uint32_t hitMs);

    /// @brief 消える時刻を過ぎたオイルを消す（申告の遅れの分だけ待ってから）
    void RemoveExpired(uint32_t nowMs);

    /// @brief その人が持っているアイテム
    std::optional<ItemKind> GetHeld(uint8_t clientId) const;

    size_t GetOilCount() const { return m_oils.size(); } ///< 今あるオイルの数

private:
    std::mt19937 m_dice;
    std::unordered_map<uint8_t, ItemKind> m_held; ///< 持っているアイテム（使ったら消える。ダッシュは使っても知らせが来ないので、次の箱で上書きされる）
    std::vector<OilRecord> m_oils;
    uint16_t m_nextOilId = 1;

    /// @brief 時刻 a が b 以降か（32bit で一周するので差で比べる）
    static bool IsAtOrAfter(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) >= 0; }
};
