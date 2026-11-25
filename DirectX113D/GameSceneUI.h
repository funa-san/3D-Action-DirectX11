#pragma once
#include <d3d11.h>
#include <array>
#include <memory>
#include <string>
#include <DirectXMath.h>

#include "Sprite2D.h"
#include "GameSceneUILayout.h"
#include "UI2Text.h"
#include "ItemSlot.h"
#include "RemoteCarState.h"
#include "PredictionCompareView.h"

#include <optional>

class ISoundPlayer;

/// @brief 左上の順位表の1行
struct StandingRow
{
    int slot = 0;          ///< 何Pか（0〜3）
    bool isMe = false;     ///< 自分の行か
    PeerLinkStats link;    ///< 相手の回線の様子（自分の行では使わない）
    bool isTimeout = false;///< 相手のパケットがしばらく届いていないか
};

/// @brief 左下のアイテムの枠に出すもの
struct ItemView
{
    ItemSlotState state = ItemSlotState::Empty;
    float pickupRate = 0.0f; ///< 取得中のゲージ（0〜1）
    bool isBoosting = false; ///< ダッシュ中か
    ItemKind kind = ItemKind::Dash; ///< 持っているアイテム（Holding の時に使う）
};

/// @brief 「スピン！」「○P がスピン！」
struct OilNoticeView
{
    int victimSlot = 0; ///< 滑った人（何P。1始まり。0 なら自分）
};

/// @brief その人（1P〜4P）の名前の出し方（自分は YOU、bot は BOT 1 など）
struct PlayerName
{
    bool isBot = false; ///< ゲームの中の bot か
    int botNumber = 0;  ///< bot の番号（BOT の後ろに出す）
};

/// @brief 「届いた順なら○P、触った時刻で○P の勝ち」
struct ItemNoticeView
{
    int winnerSlot = 0;       ///< 取った人（何P。1始まり）
    int firstArrivedSlot = 0; ///< 届いた順なら取っていた人（何P。1始まり）
};

/**
 * @class GameSceneUI
 * @brief GameSceneの2D UIを統合管理するクラス
 * @details
 * スピードメーターやラップカウンターなどのUI要素の生成、更新、描画をカプセル化し、
 * GameSceneの肥大化を防ぎます。
 */
class GameSceneUI
{
private:
    ISoundPlayer* m_sound = nullptr; ///< 順位のバーが出る時の音を鳴らす窓口（Init で受け取る）

    std::unique_ptr<Sprite2D> m_speedSprite;     // スピードメーター用の統合スプライト
    std::unique_ptr<Sprite2D> m_lapSprite;       // ラップカウンター用の統合スプライト
    std::unique_ptr<Sprite2D> m_rankSprite;      // 順位表示用の統合スプライト
	std::unique_ptr<Sprite2D> m_countdownSprite; // カウントダウン用の統合スプライト
    std::unique_ptr<Sprite2D> m_goalSprite;      // GOAL画像用スプライト
    std::unique_ptr<Sprite2D> m_selectUISprite;
    // ランキング用のスプライト
    std::unique_ptr<Sprite2D> m_playerUISprite;
    std::unique_ptr<Sprite2D> m_rankingBarSprite;
    std::unique_ptr<Sprite2D> m_timeUISprite;

    // UI2：数字の下に敷く板・帯・目盛り・小さな文字（白い画像に色を掛けて使い回す）
    std::unique_ptr<Sprite2D> m_plateSprite;     // 両側が斜めの板（順位表の行・周回）
    std::unique_ptr<Sprite2D> m_plateLeftSprite; // 左だけ斜めの板（画面の右端に付ける）
    std::unique_ptr<Sprite2D> m_bandSprite;      // カウントダウンとゴールの帯
    std::unique_ptr<Sprite2D> m_meterDialSprite;   // スピードメーターの文字盤（目盛りと数字。中央の「km/h」は消してある）
    std::unique_ptr<Sprite2D> m_meterNeedleSprite; // スピードメーターの針（画像の中心が回る軸）
    std::unique_ptr<Sprite2D> m_labelSprite;     // LAP / km/h / YOU（縦に3つ）
    std::unique_ptr<Sprite2D> m_whiteSprite;     // 画面を暗くする白い四角
    std::unique_ptr<Sprite2D> m_itemIconSprite;  // アイテムの枠・？・ダッシュの印（横に3つ）
    std::unique_ptr<Sprite2D> m_edgeSprite;      // 板の左の斜めの辺に沿う線（選んでいる行の目印）
    UI2Text m_text;                              // 短いことばと数字（回線の様子・アイテム）

    /// @brief 小さな文字の種類（m_labelSprite の上からの並び）
    enum class Label { Lap = 1, KmH = 2, You = 3 };

    // 描画用の状態を保持する変数
    int m_currentSpeedKmH = 0;        ///< 数字に出す速さ（針と同じ値を丸めたもの）
    float m_targetSpeedKmH = 0.0f;    ///< 車の今の速さ（UpdateSpeed で受け取る）
    float m_meterSpeedKmH = 0.0f;     ///< 針が指している速さ（目標へなめらかに追いかける）
    bool m_isMeterPreview = false;    ///< エディタのプレビュー中か（レース外でもメーターを出す）
    float m_meterPreviewKmH = 120.0f; ///< プレビューの速さ
    int m_currentLap = 1;

    // 順位表（左上）：前から順に、何Pか（0〜3）。自分の何Pか（-1 なら分からない）
    std::array<StandingRow, 4> m_standingRows{};
    int m_standingCount = 0;

    // アイテム（左下）
    ItemView m_item;
    bool m_isItemVisible = false;
    std::optional<ItemNoticeView> m_itemNotice;

    // 先読みの見比べ（上の真ん中。F3 の時だけ）
    PredictionCompareView m_compare;

    // オイルで滑った知らせ（アイテムの板の上）
    std::optional<OilNoticeView> m_oilNotice;

    // リザルトで「YOU」を出す行（自分が何Pか。-1 なら分からない）
    int m_localSlot = -1;
    std::array<PlayerName, 4> m_slotNames{}; ///< 1P〜4P の名前（リザルトに出す）

    // ImGuiで調整しJSONへ保存するレイアウト値
    GameSceneUILayout m_layout;

    // UI調整用のテスト再生（プレビュー）状態
    // 描画側が参照するため、エディタではなくこちらが保持する
    float m_testCountdownTimer = -2.0f;
    bool m_isTestPlaying = false;
    float m_testGoalTimer = -1.0f;
    bool m_isTestGoalPlaying = false;
    bool m_isTestRankingPlaying = false;

    // ランキングアニメーション用のタイマー
    float m_rankingAnimTimer = 0.0f;
    bool m_wasRanking = false;
    std::array<bool, 4> m_rankingSePlayed{}; ///< 各順位のバーのSEを鳴らしたか（ランキングに入るたびに戻す）

    const std::string m_uiConfigPath = "Asset/Config/gamescene_ui.json"; // 保存先

    /**
     * @brief Lapcount.png から適切なUV座標を切り出して設定する内部関数
     */
    void SetLapUV(Sprite2D* sprite, int index);

    /**
     * @brief 
     */
    void SetSpeedUV(Sprite2D* sprite, int number);

    /**
     * @brief プレイヤー(1P〜4P)のUV座標を設定する
     */
    void SetPlayerUV(Sprite2D* sprite, int playerIndex);

    /**
     * @brief ランキングバー(1位〜4位)のUV座標を設定する
     */
    void SetRankingBarUV(Sprite2D* sprite, int rankIndex);

    /**
     * @brief タイムの数字(0〜9, コロン)のUV座標を設定する
     */
    void SetTimeUV(Sprite2D* sprite, char character);

    /**
     * @brief 白い画像に色を掛けて、位置と大きさを決めて描く（板・目盛り・四角に使う）
     */
    static void DrawTinted(Sprite2D* sprite, float x, float y, float sx, float sy, float r, float g, float b, float a);

    /// @brief 小さな文字（LAP / km/h / YOU）を描く
    void DrawLabel(Label label, float x, float y, float r, float g, float b, float a);

    /// @brief 右下の丸いスピードメーター（文字盤・数字・km/h・針）
    void DrawSpeed();

    /// @brief 左上の順位表（2人以上いる時だけ）
    void DrawStandings();

    /**
     * @brief カウントダウンとゴールの帯（中心で傾ける）
     * @param alpha 濃さ
     * @param openRate 横に開いた割合（0〜1。真ん中から開く）
     * @param offsetX 横へずらす量（ゆっくり流す）
     * @param offsetY 縦へずらす量（数字が変わった時に揺らす）
     * @param squash 縦の割合（0〜1。閉じる時に縮める）
     */
    void DrawBand(float alpha, float openRate = 1.0f, float offsetX = 0.0f, float offsetY = 0.0f, float squash = 1.0f);

    /// @brief 画面全体を白く光らせる（GO! とゴールの瞬間）
    void DrawFlash(float alpha);

    /// @brief 順位表の1行の右に、相手の回線の様子（遅れの ms とロスの %）を出す
    void DrawLinkStats(const StandingRow& row, float x, float centerY);

    /// @brief 左下のアイテムの枠と、その上のお知らせ
    void DrawItem();

    /// @brief 先読みの方式と、本当の位置とのずれ（上の真ん中）
    void DrawCompare();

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
     * @brief UIのアニメーション用タイマー（テスト再生用）を更新する
     */
    void Update(float dt);

    /**
     * @brief プレイヤーの速度をもとにスピードメーターの表示を更新する
     * @param speedKmH 現在の時速（小数のまま渡すと、針が 1km/h ごとに段々にならない）
     */
    void UpdateSpeed(float speedKmH);

    /**
     * @brief プレイヤーの周回数をもとにラップカウンターの表示を更新する
     * @param currentLap 現在のラップ数（1〜3）
     */
    void UpdateLap(int currentLap);

    /**
     * @brief プレイヤーの順位をもとに順位UI（1位〜4位）の表示を更新する
     * @param rank 現在の順位（1〜4）
     */
    void UpdateRank(int rank);

    // ランキング専用のタイマー更新関数
    void UpdateRankingTimer(float dt, bool isRanking);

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
    void UpdateItem(bool isVisible, const ItemView& item);

    /**
     * @brief 「届いた順なら○P、触った時刻で○P の勝ち」を出す・消す
     * @param notice 出す中身（std::nullopt なら消す）
     */
    void UpdateItemNotice(const std::optional<ItemNoticeView>& notice) { m_itemNotice = notice; }

    /// @brief 1P〜4P の名前を更新する（リザルトの行に YOU / BOT 1 などを出す）
    void UpdatePlayerNames(const std::array<PlayerName, 4>& names) { m_slotNames = names; }

    /// @brief 先読みの見比べに出すもの（見比べ中でなければ何も描かない）
    void UpdateCompare(const PredictionCompareView& view) { m_compare = view; }

    /// @brief オイルで滑った知らせ（出さない時は nullopt）
    void UpdateOilNotice(const std::optional<OilNoticeView>& notice) { m_oilNotice = notice; }

    /**
     * @brief すべてのUI要素を描画する
     * @note SpriteManager::Instance().Begin() と End() の間で呼んでください。
     */
    void Draw(int state);

    /**
     * @brief カウントダウンのUI状態を更新して描画する
    * @param state 現在のレース状態
    * @param timer カウントダウンの残り時間
    */
    void DrawCountdown(int state, float timer);

    /**
     * @brief ゴール時のUIアニメーションを描画する
     * @param timer ゴール後の残り時間（3.0秒〜0.0秒）
     */
    void DrawGoal(float timer);


    void DrawResultSelect(int cursorIndex);

    /**
     * @brief 画像を使ったランキング結果を描画する
     * @param finalRanking 1位〜4位のプレイヤーインデックス(0〜3)の配列
     * @param finalTimes   1位〜4位のゴールタイムの配列
     */
    void DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes);

    /**
    * @brief レイアウト値への参照を取得する（エディタからの調整用）
    */
    GameSceneUILayout& GetLayout() { return m_layout; }

    /**
     * @brief 現在のレイアウト値をJSONへ保存する
     */
    void SaveLayout() const { m_layout.Save(m_uiConfigPath); }

    // --- プレビュー再生（エディタからの要求を受ける） ---
    void StartCountdownPreview();
    void StartGoalPreview();
    void ToggleRankingPreview();
    bool IsRankingPreviewActive() const { return m_isTestRankingPlaying; }
    bool IsMeterPreviewActive() const { return m_isMeterPreview; }
    void SetMeterPreviewActive(bool isActive) { m_isMeterPreview = isActive; }
    float& MeterPreviewSpeed() { return m_meterPreviewKmH; }
};