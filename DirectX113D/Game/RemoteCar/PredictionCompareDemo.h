/**
 * @file PredictionCompareDemo.h
 * @brief 他車の先読みの見比べ（審査やデモで、先読みがない時とある時を同じ画面で見せる）
 * @details
 * ゲームの中の bot は同じ PC で動いているので、通信を通らない「本当の位置」が分かる。
 * 届いた座標から先読みして描いている車（いつもの他車）に本当の位置を薄い車で重ね、
 * どれだけずれているかを、車の長さで何台分かの直近の平均で出す。
 * 1〜4 のキーで先読みの方式を切り替えると、同じ回線のまま違いが見える。
 * 人間の相手は本当の位置が分からないので、比べるのは bot だけ
 */
#pragma once
#include "Game/RemoteCar/PredictionCompareView.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Domain/Car/RemotePrediction.h"
#include "Engine/Utility/TransformData.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <deque>
#include <vector>

class IInputDevice;
class LocalBotManager;

class PredictionCompareDemo
{
public:
    /**
     * @brief キーで切り替える（F3 で見比べの表示、見比べ中は 1〜4 で先読みの方式）
     * @param input キーを読む入力の窓口
     * @param remoteCars 方式を切り替える他車
     */
    void HandleInput(const IInputDevice& input, RemoteCarManager& remoteCars);

    /**
     * @brief bot の本当の位置を求め、描いている車とのずれを測る（他車の UpdateDisplay の後に呼ぶ）
     * @param remoteCars 描いている他車（描いた時刻も、ここから読む）
     * @param localBots 本当の位置を聞く bot（この PC で走っている bot だけが比べられる）
     * @param frameNowMs このフレームの時刻（平均を取る期間に使う）
     */
    void Update(const RemoteCarManager& remoteCars, const LocalBotManager& localBots, uint32_t frameNowMs);

    /**
     * @brief 本当の位置に薄い車を描く（他車を描いた後に呼ぶ）
     * @param context DirectX のデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param remoteCars 車の見た目を借りる他車
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
        const RemoteCarManager& remoteCars) const;

    /// @brief 見比べ中か（いつものゴーストは、見比べ中は出さない。薄い車が2種類あると見分けられない）
    bool IsEnabled() const { return m_isEnabled; }

    /**
     * @brief 画面に出す様子
     * @param mode 今の先読みの方式
     */
    PredictionCompareView GetView(RemotePrediction::Mode mode) const;

private:
    static constexpr float TRUE_CAR_ALPHA = 0.35f;      ///< 本当の位置に描く車の不透明度
    static constexpr uint32_t AVERAGE_WINDOW_MS = 3000; ///< ずれの平均を取る期間（切り替えてから数字が落ち着くまでの長さ）

    /// @brief 1フレームぶんのずれ（その時に測れた bot の平均）
    struct GapSample
    {
        uint32_t timeMs = 0;
        float gapCars = 0.0f;
    };

    /// @brief 本当の位置に描く車
    struct TrueCar
    {
        uint8_t id = 0;
        TransformData pose;
    };

    bool m_isEnabled = false;
    std::vector<TrueCar> m_trueCars; ///< このフレームに描く、本当の位置の車
    std::deque<GapSample> m_samples; ///< 直近のずれ（古い順）

    /// @brief 方式を切り替える（前の方式のずれは捨てる。混ぜると数字が切り替えた後の方式を表さない）
    void SelectMode(RemoteCarManager& remoteCars, RemotePrediction::Mode mode);
};
