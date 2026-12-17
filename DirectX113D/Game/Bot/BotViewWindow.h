/**
 * @file BotViewWindow.h
 * @brief bot の視点を、ゲームとは別のウィンドウに映す
 * @details
 * bot の後ろを、自分の画面と同じカメラの動きで追う。追うのは通信を通らない本当の位置なので、
 * 「相手の PC の画面では、相手の車がどう動いているか」が見える（自分の画面の他車は、届いた座標からの先読み）。
 * 上には自分の画面と同じ UI（スピードメーター・周回・順位・順位表・アイテム・他車の札）を、bot の値で出す。
 * 音の同期の確認の間は、音を出している bot のウィンドウの下の真ん中に、bot が本当に踏んでいる操作をランプで出す。
 * 聞こえた音と見比べると、音が遅れていないかが分かる。
 * 1つのウィンドウは1台の bot を映し続ける（BotViewSet が最大3つまで開き、全部の bot を同時に見られる）。
 * ウィンドウはロビーとレースをまたいで開いたまま。レースの外では待っている表示を出す。
 * その bot の車は本当の位置に描くので、ブレーキランプも本当の操作で光らせる（自分の画面の他車は、届いた操作で光る）。
 *
 * コースや車を描くのはシーン（持っている物を知っているため）。ここはカメラと UI と、描く先のウィンドウだけを持つ。
 * UI に出す値（順位など）もシーンが入れる（GetUI）
 */
#pragma once
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/RenderTexture.h"
#include "Engine/Graphics/SubWindow.h"
#include "Engine/Object/GameObject.h"
#include "Game/Bot/LocalBot.h"
#include "Game/Car/BrakeLamp.h"
#include "Game/UI/GameSceneUI.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class ISoundPlayer;

class BotViewWindow
{
public:
    /// @brief コースや車を描く関数（カメラの行列を受け取る）
    using DrawWorld = std::function<void(const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)>;

    /// @brief UI を描く関数（2D の描き始めと終わりは、このクラスが呼ぶ）
    using DrawHud = std::function<void(GameSceneUI& ui)>;

    /// @param botNumber 映す bot の番号（BOT 1 の 1）
    explicit BotViewWindow(int botNumber);

    /**
     * @brief ウィンドウを開く（ロビーで開いた時は、レースが始まるまで待っている表示）
     * @param device ゲームと同じデバイス
     * @param owner ゲームのウィンドウ
     * @param tileIndex 何枚目のウィンドウか（重ならないように並べる）
     */
    bool Open(ID3D11Device* device, HWND owner, int tileIndex);

    /**
     * @brief レース用にする（カメラの動き方を写し、UI を作り直す。レースの画面の初期化で呼ぶ）
     * @details ウィンドウはレースをまたいで開いたままなので、前のレースの結果の表示を残さないよう UI は毎回作る
     * @param device ゲームと同じデバイス
     * @param sound UI が使う音の窓口（リザルトの音。bot のウィンドウでは鳴らさない）
     * @param playerCamera 自分の画面のカメラ（距離・高さ・動き方の設定を写す）
     */
    void BeginRace(ID3D11Device* device, ISoundPlayer& sound, const Camera& playerCamera);

    /**
     * @brief レースの外（ロビーなど）で、待っている表示にする（毎フレーム呼ぶ）
     * @param bot 映す bot（外されていれば nullptr）
     * @param dt フレームの経過時間
     */
    void ShowWaiting(const LocalBot* bot, float dt);

    /// @brief このフレームに描いたかを返し、印を消す（レースの画面が描かなかったウィンドウを、待っている表示で出すため）
    bool ConsumeRendered();

    /// @brief 閉じるボタンが押されたか
    bool IsCloseRequested() const { return m_window.IsCloseRequested(); }

    /**
     * @brief bot を追ってカメラを動かす（毎フレーム、他車の表示の後に呼ぶ）
     * @param bot 映す bot（GetBotNumber の bot。外されていれば nullptr）
     * @param displayMs 自分の画面で他車を描いた時刻（同じ時刻の bot を映す）
     * @param showLamps 操作のランプを出すか（音の同期の確認で、この bot が音を出している間だけ）
     */
    void Update(const LocalBot* bot, uint32_t displayMs, float dt, bool showLamps);

    /// @brief 映す bot の番号
    int GetBotNumber() const { return m_botNumber; }

    /// @brief 映す bot の、サーバーが決めた ID（まだ映していなければ nullopt）
    std::optional<uint8_t> GetBotClientId() const { return m_botClientId; }

    /**
     * @brief 映している bot のブレーキランプの光を作る（本当の操作で光らせる。その bot を描いた時に呼ぶ）
     * @param pose その bot を描いた姿勢
     * @param bodyOffsetY 車の中での車体の高さ
     * @param out 作った光を足す先
     */
    void EmitBrakeLamp(const TransformData& pose, float bodyOffsetY, std::vector<GlowQuad>& out) const;

    /// @brief 映している bot の本当の位置（走っていない間は nullopt）
    const std::optional<BotTruePose>& GetPose() const { return m_pose; }

    /// @brief 映している bot の HUD の中身（最後の Update の時の値）
    const BotHudInfo& GetHudInfo() const { return m_hud; }

    /// @brief bot の視点のカメラ（他車の札の位置を求めるのに使う）
    const Camera& GetCamera() const { return m_camera; }

    /// @brief bot の画面の UI（シーンが毎フレーム値を入れる。BeginRace の後だけ使える）
    GameSceneUI& GetUI() { return *m_ui; }

    /// @brief レース用の UI があるか（BeginRace の後）
    bool HasRaceUI() const { return m_ui != nullptr; }

    /// @brief 描いて表示する（ゲームの画面を表示した後に呼ぶ）
    void Render(ID3D11DeviceContext* context, const DrawWorld& drawWorld, const DrawHud& drawHud);

private:
    static constexpr UINT WINDOW_WIDTH = 640;   ///< 開いた時の大きさ（端を引っ張れば変えられる）
    static constexpr UINT WINDOW_HEIGHT = 360;

    SubWindow m_window;
    RenderTexture m_scene;   ///< ポストプロセスの前の絵（ゲームの画面と同じ 1280x720）
    Camera m_camera;
    GameObject m_followPoint; ///< カメラが追う印（bot の本当の位置に毎フレーム置く。何も描かない）
    std::unique_ptr<GameSceneUI> m_ui; ///< 自分の画面と同じ UI（値は bot のもの。レースごとに作る）
    bool m_isRendered = false; ///< このフレームに描いたか

    const int m_botNumber;   ///< 映す bot の番号
    std::optional<uint8_t> m_botClientId; ///< 映す bot の ID（最後に見つけた時の値）
    std::optional<BotTruePose> m_pose;
    BrakeLamp m_brakeLamp;   ///< 映している bot のブレーキランプ（本当のサイドブレーキで光る）
    BotHudInfo m_hud;
    bool m_showLamps = false;
    bool m_isAccel = false;  ///< 本当にアクセルを踏んでいるか
    bool m_isDrift = false;  ///< 本当にドリフトしているか

    /// @brief 下の真ん中の、操作のランプ
    void DrawLamps(ID3D11DeviceContext* context, ID3D11RenderTargetView* target) const;

    /// @brief UI を、このウィンドウの大きさに合わせて描く
    void RenderHud(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const DrawHud& drawHud);
};
