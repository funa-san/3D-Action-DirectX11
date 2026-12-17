/**
 * @file OtherCarTouchTracker.h
 * @brief 他車が今のフレームで動いた線分を出す（箱を通ったかを、自分の画面で先に調べるため）
 * @details
 * 他車が箱を取ったかを決めるのはサーバーで、結果が届くのは「相手→サーバーの片道 ＋ 取り合いの窓 ＋ サーバー→自分の片道」の後。
 * 他車は先読みで「今」の位置に描いているので、待っていると車が箱を通り過ぎてから箱が消えて見える。
 * そこで、自分の画面で他車が箱を通ったら、見た目だけ先に隠す（決めるのは今までどおりサーバー）。
 *
 * 取れない車の線分は出さない（その車の画面では箱が消えないので、こちらだけ隠すと食い違う）
 * - アイテムを持っている車（取った結果が届いてから、ダッシュを使うかオイルを置くまで）
 * - ゴールした車・通信が途絶えた車
 * - 1フレームで大きく動いた車（新しい状態に瞬間移動した。通った道ではない）
 * 描画も通信も知らない（テストできるように、位置と状態だけを受け取る）
 */
#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

/// @brief このフレームの他車1台の様子
struct OtherCarSample
{
    uint8_t id = 0;
    DirectX::XMFLOAT2 pos = { 0.0f, 0.0f }; ///< 描いている位置（XZ）
    bool isBoosting = false;                ///< ダッシュ中か（持っていたアイテムを使った）
    bool canTouch = true;                   ///< 箱に触れる状態か（ゴールした・通信が途絶えた車は false）
};

/// @brief 他車がこのフレームで動いた線分
struct OtherCarMove
{
    uint8_t id = 0;
    DirectX::XMFLOAT2 from = { 0.0f, 0.0f };
    DirectX::XMFLOAT2 to = { 0.0f, 0.0f };
};

class OtherCarTouchTracker
{
public:
    static constexpr float MAX_MOVE_PER_FRAME = 1000.0f; ///< これより大きく動いたら瞬間移動とみなす（他車の SNAP_DISTANCE と同じ）

    /// @brief 前のフレームの位置と、持っているかの記録を消す（レースの始め）
    void Reset();

    /// @brief その車がアイテムを取った（サーバーの結果）。使うまでは箱を通っても取れない
    void OnItemWon(uint8_t id);

    /// @brief その車がアイテムを使った（オイルを置いた知らせが届いた）
    void OnItemUsed(uint8_t id);

    /**
     * @brief このフレームの他車の位置を受け取り、箱を取れる車が動いた線分を返す
     * @param cars 今いる他車（いなくなった車の記録は捨てる）
     * @param out 箱を取れる車の線分（中身を入れ替える）
     */
    void Update(const std::vector<OtherCarSample>& cars, std::vector<OtherCarMove>& out);

    /// @brief アイテムを持っているとみなしている車か（テスト・確認用）
    bool IsHolding(uint8_t id) const;

private:
    /// @brief 他車1台分の記録
    struct Record
    {
        DirectX::XMFLOAT2 lastPos = { 0.0f, 0.0f };
        bool isHolding = false;
        bool seenThisFrame = false;
    };
    std::unordered_map<uint8_t, Record> m_records;
};
