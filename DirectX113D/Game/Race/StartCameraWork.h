/**
 * @file StartCameraWork.h
 * @brief スタート前のカメラの動き（3,2,1 が始まるまで）
 * @details
 * カット1：並んだ車の横を前から後ろへ流して、自分の車の横で止まる
 * カット2：自分の車の正面から、右側を通って真後ろへ回り込み、走る時のカメラの位置にぴったり着く
 *
 * 進み具合（0〜1）から置き方を求めるだけの計算。時計も描画も知らないのでテストできる。
 * 進み具合は GO の時刻から逆算して渡すので、どの端末でも 3,2,1 と同時に演出が終わる
 */
#pragma once
#include <DirectXMath.h>

/// @brief カメラの置き方
struct StartCameraPose
{
    DirectX::XMFLOAT3 eye = {};    ///< カメラの位置
    DirectX::XMFLOAT3 target = {}; ///< 見る点
};

class StartCameraWork
{
public:
    static constexpr float LENGTH_SEC = 3.0f; ///< 演出の長さ（GO の6秒前から3秒前まで）
    static constexpr float FADE_SEC = 0.7f;   ///< 黒い画面から明るくなるまでの時間
    static constexpr float CUT_RATIO = 0.45f; ///< カット1が終わり、カット2に切り替わる割合

    /// @brief 動きを決めるのに使うもの
    struct Scene
    {
        DirectX::XMFLOAT3 carPos = {};   ///< 自分の車の位置
        float carYawDeg = 0.0f;          ///< 自分の車の向き（度）
        bool hasLeadCar = false;         ///< 自分より前に並んでいる車がいるか
        DirectX::XMFLOAT3 leadPos = {};  ///< 先頭に並んでいる車の位置
        float chaseDistance = 400.0f;    ///< 走る時のカメラの距離
        float chaseHeight = 120.0f;      ///< 走る時のカメラの高さ
        float chaseLookRatio = 0.25f;    ///< 走る時のカメラが見る高さ（カメラの高さに対する割合）
    };

    /**
     * @brief 進み具合から、カメラの置き方を求める
     * @param scene 車の並びと、走る時のカメラ
     * @param progress 進み具合（0 で始まり、1 で終わり）
     */
    static StartCameraPose Evaluate(const Scene& scene, float progress);

    /**
     * @brief GO までの秒数から、進み具合を求める
     * @param secondsUntilGo GO までの秒数
     * @param countdownSec 3,2,1 の長さ（この時に 1 になる）
     */
    static float ToProgress(float secondsUntilGo, float countdownSec);

private:
    static StartCameraPose EvaluateDolly(const Scene& scene, float t); ///< カット1
    static StartCameraPose EvaluateOrbit(const Scene& scene, float t); ///< カット2
};
