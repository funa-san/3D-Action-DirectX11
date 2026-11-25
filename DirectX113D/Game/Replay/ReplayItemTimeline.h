/**
 * @file ReplayItemTimeline.h
 * @brief リプレイのアイテムの取り合いを、時刻で引けるようにする（その時刻の箱の見え方と、読める出来事の一覧）
 * @details
 * 記録した出来事（自分が触れた・結果が届いた）だけから決める。描画も画面も知らないので、単体でテストできる。
 * 箱の見え方は、ゲームの時と同じ決まりで当てる
 * （触れたら隠す・取られたら戻る時刻まで隠す・誰も取らなければ出す・結果が来ないまま時間切れになったら出す）。
 * 毎回最初から当て直すので、巻き戻しても正しい（出来事は1レースで多くて数十）。
 */
#pragma once
#include "Game/Replay/ReplayData.h"
#include "ItemRules.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class ReplayItemTimeline
{
public:
    /// @brief 一覧の1行（記録した出来事を、読める文にしたもの）
    struct Row
    {
        int32_t timeMs = 0;           ///< GOからの時刻
        std::string text;             ///< 何が起きたか
        bool isDecidedByTime = false; ///< 届いた順とは違う人が取ったか（時刻で決めた効果が出た場面）
    };

    /// @brief その時刻の、箱1つの見え方
    enum class BoxState : uint8_t
    {
        Available, ///< 出ている
        Pending,   ///< 自分が触れて、結果を待っている（隠す）
        Taken,     ///< 取られた（戻る時刻まで隠す）
    };

    /// @brief 箱1つの見え方と、戻る時刻
    struct BoxView
    {
        BoxState state = BoxState::Available;
        int32_t respawnMs = 0; ///< Taken のみ：戻る、GOからの時刻
    };

    using BoxViews = std::array<BoxView, ITEM_BOX_COUNT>;

    /**
     * @brief 記録した出来事を受け取り、一覧とまとめの数を作る
     * @param events 記録した出来事（時刻の順）
     * @param myClientId 記録した人のID（「自分が取った」を見分ける）
     */
    void Init(const std::vector<ReplayItemEvent>& events, uint8_t myClientId);

    /**
     * @brief その時刻の、すべての箱の見え方を求める
     * @param nowMs 再生の時刻（GOからのミリ秒）
     */
    BoxViews ComputeBoxes(int32_t nowMs) const;

    /// @brief 一覧（起きた順）
    const std::vector<Row>& GetRows() const { return m_rows; }

    /// @brief 自分が取った回数
    int GetMyTakeCount() const { return m_myTakeCount; }

    /// @brief 届いた順とは違う人が取った回数
    int GetDecidedByTimeCount() const { return m_decidedByTimeCount; }

private:
    std::vector<ReplayItemEvent> m_events; ///< 記録した出来事
    std::vector<Row> m_rows;               ///< 一覧
    int m_myTakeCount = 0;
    int m_decidedByTimeCount = 0;

    /// @brief 届いた順なら別の人が取っていた結果か
    static bool IsDecidedByTime(const ReplayItemEvent& itemEvent);
};