#pragma once
#include <d3d11.h>
#include <array>
#include <optional>
#include <string>

#include "Game/UI/GameSceneUILayout.h"
#include "Game/UI/HudPainter.h"
#include "Game/UI/SpeedMeterHud.h"
#include "Game/UI/StandingsHud.h"
#include "Game/UI/ItemHud.h"
#include "Game/UI/CompareHud.h"
#include "Game/UI/LapRankHud.h"
#include "Game/UI/RaceBannerHud.h"
#include "Game/UI/ResultHud.h"

class ISoundPlayer;

/**
 * @class GameSceneUI
 * @brief GameSceneの2D UIをまとめる窓口
 * @details
 * 前は1つのクラスがスピードメーター・順位表・アイテム・カウントダウン・リザルトなどを全部描いていた（約1100行）。
 * 今は、画面の部分ごとの部品に分け（単一責任の原則）、このクラスは部品を持って順番に呼ぶだけにした。
 * - SpeedMeterHud : 右下のスピードメーター
 * - StandingsHud  : 左上の順位表（回線の様子）
 * - ItemHud       : 左下のアイテムとお知らせ
 * - CompareHud    : 上の真ん中の、先読みの見比べ
 * - LapRankHud    : 周回と自分の順位
 * - RaceBannerHud : 3,2,1・GO!・FINISH の帯の演出
 * - ResultHud     : リザルトの順位のバーと、その後の選択
 * 共通の画像・文字・色は HudPainter に、位置と大きさは GameSceneUILayout にある。
 * 外から使う関数は前と同じなので、GameScene とエディタは書き換えていない
 */
class GameSceneUI
{
public:
    GameSceneUI() = default;
    ~GameSceneUI() = default;

    /**
     * @brief UI全体の初期化とアセットのロードを行う
     * @param device DirectX11デバイス
     * @param sound 順位のバーが出る時の音を鳴らす窓口（UI より長く生きるもの）
     */
    void Init(ID3D11Device* device, ISoundPlayer& sound);

    /**
     * @brief 針の動きと、エディタのプレビューの時間を進める
     */
    void Update(float dt);

    /**
     * @brief プレイヤーの速度をもとにスピードメーターの表示を更新する
     * @param speedKmH 現在の時速（小数のまま渡すと、針が 1km/h ごとに段々にならない）
     */
    void UpdateSpeed(float speedKmH) { m_speedMeter.SetTargetSpeed(speedKmH); }

    /// @brief 周回数（1〜3）
    void UpdateLap(int currentLap) { m_lapRank.SetLap(currentLap); }

    /// @brief 順位（1〜4）
    void UpdateRank(int rank) { m_lapRank.SetRank(rank); }

    /// @brief リザルトの順位のバーを出すアニメーションの時間を進める
    void UpdateRankingTimer(float dt, bool isRanking) { m_result.UpdateTimer(dt, isRanking); }

    /**
     * @brief 左上の順位表の並びを更新する
     * @param rowsInOrder 前から順に、1行ずつ（何Pか・自分か・回線の様子）
     * @param count 人数（1人なら順位表を出さない）
     * @param localSlot 自分が何Pか（-1 なら分からない。リザルトの「YOU」に使う）
     */
    void UpdateStandings(const std::array<StandingRow, 4>& rowsInOrder, int count, int localSlot);

    /**
     * @brief 左下のアイテムの枠の中身を更新する（毎フレーム呼ぶ）
     * @param isVisible 出すか（走っている間で、アイテムを使える時だけ）
     * @param item 持ち物の様子
     */
    void UpdateItem(bool isVisible, const ItemView& item) { m_item.SetItem(isVisible, item); }

    /// @brief 「届いた順なら○P、触った時刻で○P の勝ち」を出す・消す（nullopt なら消す）
    void UpdateItemNotice(const std::optional<ItemNoticeView>& notice) { m_item.SetItemNotice(notice); }

    /// @brief 1P〜4P の名前を更新する（リザルトの行に YOU / BOT 1 などを出す）
    void UpdatePlayerNames(const std::array<PlayerName, 4>& names) { m_result.SetPlayerNames(names); }

    /// @brief 先読みの見比べに出すもの（見比べ中でなければ何も描かない）
    void UpdateCompare(const PredictionCompareView& view) { m_compare.SetView(view); }

    /// @brief オイルで滑った知らせ（出さない時は nullopt）
    void UpdateOilNotice(const std::optional<OilNoticeView>& notice) { m_item.SetOilNotice(notice); }

    /**
     * @brief レース中の UI をまとめて描く
     * @note SpriteManager::Instance().Begin() と End() の間で呼んでください。
     */
    void Draw(int state);

    /**
     * @brief カウントダウンのUIを描画する
     * @param state 現在のレース状態
     * @param timer カウントダウンの残り時間
     */
    void DrawCountdown(int state, float timer) { m_banner.DrawCountdown(m_painter, m_layout, state, timer); }

    /**
     * @brief ゴール時のUIアニメーションを描画する
     * @param timer ゴール後の残り時間（3.0秒〜0.0秒）
     */
    void DrawGoal(float timer) { m_banner.DrawGoal(m_painter, m_layout, timer); }

    /// @brief リザルトの後の選択肢を描く
    void DrawResultSelect(int cursorIndex) { m_result.DrawSelect(m_painter, m_layout, cursorIndex); }

    /**
     * @brief 画像を使ったランキング結果を描画する
     * @param finalRanking 1位〜4位のプレイヤーインデックス(0〜3)の配列
     * @param finalTimes   1位〜4位のゴールタイムの配列
     */
    void DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes)
    {
        m_result.DrawRanking(m_painter, m_layout, finalRanking, finalTimes);
    }

    /// @brief レイアウト値への参照を取得する（エディタからの調整用）
    GameSceneUILayout& GetLayout() { return m_layout; }

    /// @brief 現在のレイアウト値をJSONへ保存する
    void SaveLayout() const { m_layout.Save(m_uiConfigPath); }

    // --- プレビュー再生（エディタからの要求を受ける） ---
    void StartCountdownPreview() { m_banner.StartCountdownPreview(); }
    void StartGoalPreview() { m_banner.StartGoalPreview(); }
    void ToggleRankingPreview() { m_result.TogglePreview(); }
    bool IsRankingPreviewActive() const { return m_result.IsPreviewActive(); }
    bool IsMeterPreviewActive() const { return m_speedMeter.IsPreviewActive(); }
    void SetMeterPreviewActive(bool isActive) { m_speedMeter.SetPreviewActive(isActive); }
    float& MeterPreviewSpeed() { return m_speedMeter.PreviewSpeed(); }

private:
    const std::string m_uiConfigPath = "Asset/Config/gamescene_ui.json"; ///< 保存先
    GameSceneUILayout m_layout; ///< ImGuiで調整しJSONへ保存するレイアウト値

    HudPainter m_painter;       ///< 共通の画像・文字
    SpeedMeterHud m_speedMeter;
    StandingsHud m_standings;
    ItemHud m_item;
    CompareHud m_compare;
    LapRankHud m_lapRank;
    RaceBannerHud m_banner;
    ResultHud m_result;
};
