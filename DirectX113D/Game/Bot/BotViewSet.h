/**
 * @file BotViewSet.h
 * @brief bot の視点のウィンドウをまとめて持つ（ロビーとレースをまたいで開いたままにする）
 * @details
 * bot を部屋に足したら、その bot のウィンドウをすぐ開く（最大3つ）。レースが始まると、同じウィンドウがそのまま bot の視点を映す。
 * 前はレースの画面（GameScene）が持っていたので、レースのたびに F7 で開き直す必要があり、ロビーでは開けなかった。
 * bot と同じくシーンより長く生きるので、持ち主は Application。シーンへは SceneServices で渡す
 *
 * - 閉じるボタンで閉じたウィンドウは、F7 を押すまで開き直さない
 * - F7：1つでも開いていれば全部閉じる。全部閉じていれば、部屋にいる bot の分を全部開く
 * - レースの画面が描かなかったフレーム（ロビーなど）は、待っている表示にして出す
 */
#pragma once
#include "Game/Bot/BotViewWindow.h"

#include <d3d11.h>
#include <memory>
#include <set>
#include <vector>

class Camera;
class ISoundPlayer;
class LocalBotManager;

class BotViewSet
{
public:
    static constexpr size_t MAX_VIEWS = 3; ///< 開くウィンドウの数の上限（bot は最大3台）

    /**
     * @brief ウィンドウを作るのに使う物を受け取る（Application の初期化で1回呼ぶ）
     * @param device ゲームと同じデバイス
     * @param owner ゲームのウィンドウ
     * @param sound レースの UI が使う音の窓口
     */
    void Init(ID3D11Device* device, HWND owner, ISoundPlayer& sound);

    /**
     * @brief 部屋にいる bot に合わせてウィンドウを開く・閉じる（毎フレーム、bot の更新の後に呼ぶ）
     * @param bots ゲームの中の bot
     */
    void Sync(const LocalBotManager& bots);

    /// @brief F7：1つでも開いていれば全部閉じ、全部閉じていれば全部開く
    void Toggle(const LocalBotManager& bots);

    /**
     * @brief レースが始まった（GameScene の初期化で、カメラを作った後に呼ぶ）
     * @details 開いているウィンドウのカメラの動き方と UI をレース用に作り直す（前のレースの結果の表示を残さない）
     * @param camera レースの画面のカメラ（レースの途中で開いたウィンドウにも写す）
     */
    void BeginRace(const Camera& camera);

    /**
     * @brief レースの画面を抜けた（GameScene のデストラクタで呼ぶ）
     * @param camera BeginRace で渡したカメラ（違えば何もしない。初期化されずに捨てられたシーンが、今のレースを消さないように）
     */
    void EndRace(const Camera* camera);

    /// @brief 開いているウィンドウ（レースの画面が bot を追わせ、描く）
    const std::vector<std::unique_ptr<BotViewWindow>>& GetViews() const { return m_views; }

    /**
     * @brief このフレームにレースの画面が描かなかったウィンドウを、待っている表示で出す（シーンの別ウィンドウの描画の後に呼ぶ）
     * @param context デバイスコンテキスト
     * @param bots ゲームの中の bot（タイトルに出す様子）
     * @param dt フレームの経過時間
     */
    void RenderWaiting(ID3D11DeviceContext* context, const LocalBotManager& bots, float dt);

    /// @brief 全部閉じる（アプリを終える時。デバイスより先に）
    void CloseAll() { m_views.clear(); }

private:
    ID3D11Device* m_device = nullptr;
    HWND m_owner = nullptr;
    ISoundPlayer* m_sound = nullptr;
    const Camera* m_raceCamera = nullptr; ///< 今のレースのカメラ（レースの画面にいない時は nullptr）

    std::vector<std::unique_ptr<BotViewWindow>> m_views;
    std::set<int> m_dismissed; ///< 閉じるボタンや F7 で閉じた bot の番号（F7 で開くまで開き直さない）

    /// @brief その bot のウィンドウを開く（開けたら true）
    bool OpenFor(int botNumber);

    /// @brief その bot のウィンドウが開いているか
    bool IsOpen(int botNumber) const;
};
