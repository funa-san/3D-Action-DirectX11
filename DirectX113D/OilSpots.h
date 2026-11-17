/**
 * @file OilSpots.h
 * @brief コースに置かれたオイルの一覧と、踏んだかの判定（自分の画面とゲームの中の bot で同じものを使う）
 * @details
 * 描画も通信も知らない。時刻はすべてローカル時刻で受け取る（サーバー時刻からの直しは通信の層がする）。
 * - 自分が置いたオイルは、サーバーの返事を待たずにすぐ出す（手応えを遅らせない）。返事が来たら番号と時刻をサーバーのものにそろえる
 * - 踏んだかは、踏む本人（この一覧を持っている側）の車で決める。1つのオイルで滑るのは1回だけ
 */
#pragma once
#include <DirectXMath.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

/// @brief サーバーが知らせてきたオイル（時刻はローカル時刻に直してある）
struct OilPlacement
{
    uint16_t oilId = 0;           ///< サーバーが付けた番号
    uint8_t ownerId = 0;          ///< 置いた人
    uint8_t placeSeq = 0;         ///< 置いた人が付けた番号（自分の画面に先に出したオイルと結び付ける）
    DirectX::XMFLOAT3 pos = {};   ///< 置いた場所
    uint32_t activeLocalMs = 0;   ///< 効き始める時刻
    uint32_t expireLocalMs = 0;   ///< 消える時刻
};

/// @brief 誰かがオイルで滑ったという知らせ（サーバーが確かめたもの）
struct OilHitNotice
{
    uint8_t victimId = 0; ///< 滑った人
    uint16_t oilId = 0;   ///< 滑ったオイル
};

/// @brief コースにあるオイル1つ
struct OilSpot
{
    std::optional<uint16_t> oilId; ///< サーバーが付けた番号（自分が置いて、まだ返事が来ていない間は空）
    uint8_t ownerId = 0;
    uint8_t placeSeq = 0;
    DirectX::XMFLOAT3 pos = {};
    uint32_t appearLocalMs = 0;    ///< 画面に出した時刻（落ちて広がる演出の起点）
    uint32_t activeLocalMs = 0;    ///< 効き始める時刻
    uint32_t expireLocalMs = 0;    ///< 消える時刻
    bool hasHitMe = false;         ///< この一覧の持ち主がもう踏んだか（同じオイルで2回は滑らない）
};

/// @brief 踏んだオイル
struct OilHit
{
    std::optional<uint16_t> oilId; ///< サーバーの番号（自分が置いたばかりで、まだ返事が無いオイルなら空。その時はサーバーに知らせない）
    uint8_t ownerId = 0;           ///< 置いた人
};

class OilSpots
{
public:
    /// @brief すべて消す（レースの始めに呼ぶ）
    void Reset() { m_spots.clear(); }

    /**
     * @brief 自分が置いたオイルを、サーバーの返事を待たずに出す
     * @param myId 自分の ID
     * @param placeSeq 自分が付けた番号（返事と結び付ける）
     * @param pos 置いた場所
     * @param placeLocalMs 置いたローカル時刻（効き始めと消える時刻は、ここからの決まった時間で仮に決める）
     */
    void AddOwn(uint8_t myId, uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs);

    /**
     * @brief サーバーが知らせてきたオイルを反映する
     * @details 自分が置いたものなら、先に出したオイルの番号と時刻をサーバーのものにする（全員の画面で同じ時刻に効き始めて消える）
     * @param placement 届いたオイル
     * @param myId 自分の ID
     * @param nowLocalMs 届いたローカル時刻（ほかの人のオイルは、ここから広がり始める）
     */
    void Apply(const OilPlacement& placement, uint8_t myId, uint32_t nowLocalMs);

    /**
     * @brief 車がオイルを踏んだかを調べる（踏んだら、そのオイルには踏んだ印を付ける）
     * @param posX 車の位置X
     * @param posZ 車の位置Z
     * @param timeLocalMs その位置の時刻（物理のステップの時刻）
     * @return 踏んだオイル（効いているオイルの中で、まだ踏んでいないものだけ）
     */
    std::optional<OilHit> FindHit(float posX, float posZ, uint32_t timeLocalMs);

    /// @brief 消える時刻を過ぎたオイルを消す
    void RemoveExpired(uint32_t nowLocalMs);

    const std::vector<OilSpot>& GetSpots() const { return m_spots; } ///< 今あるオイル（描く側が読む）

    /// @brief そのオイルを置いた人（無ければ nullopt。滑った知らせが、自分のオイルかを見るのに使う）
    std::optional<uint8_t> FindOwner(uint16_t oilId) const
    {
        for (const OilSpot& spot : m_spots)
        {
            if (spot.oilId && *spot.oilId == oilId) return spot.ownerId;
        }
        return std::nullopt;
    }

private:
    std::vector<OilSpot> m_spots;

    /// @brief 時刻 a が b 以降か（32bit で一周するので差で比べる）
    static bool IsAtOrAfter(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) >= 0; }
};
