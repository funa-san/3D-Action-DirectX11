/**
 * @file Camera.h
 * @brief 車を滑らかに追うカメラ（固定の位置に置くこともできる）
 */
#pragma once
#include "Engine/Graphics/Camera/CameraTuning.h"
#include <DirectXMath.h>

class GameObject;

/**
 * @class Camera
 * @brief 追う相手の後ろへ、ばねでなめらかに回り込むカメラ
 * @details
 * 持ち主はシーンです（`std::unique_ptr<Camera>`）。シーンが毎フレーム `Update(dt)` を呼び、
 * `GetView()`・`GetProj()` で描く時の行列を取り出します。
 *
 * 以前はコンポーネント（`CameraComponent`）で、カメラ用の GameObject に1つだけ付けていました。
 * 普通のクラスにしたのは、カメラは **いつも1つの部品だけで、組み合わせが変わらない** からです。
 * コンポーネントは、車のように「動かし方が4種類あり、見た目は共通」という、組み合わせが変わる物にだけ使います。
 *
 * 追う相手は GameObject のまま受け取ります（車の位置と向きを読むため）。
 */
class Camera
{
private:
    DirectX::XMFLOAT3 m_eye;    ///< カメラの現在位置（視点）
    DirectX::XMFLOAT3 m_target; ///< 注視点の現在位置
    DirectX::XMMATRIX m_view = DirectX::XMMatrixIdentity();  ///< ビュー行列
    DirectX::XMMATRIX m_proj = DirectX::XMMatrixIdentity();  ///< プロジェクション行列

    float m_distance = 600.0f;  ///< 停止時の基準距離（JSONとデバッグUIから調整する）
    float m_height = 200.0f;
    float m_currentYaw = 0.0f;

    // 速さに応じて伸び縮みする、実際に使っている距離
    float m_currentDistance = 0.0f;

    // 前フレームの追従対象の位置（速さを求めるために使う）
    DirectX::XMFLOAT3 m_prevFollowPos = { 0.0f, 0.0f, 0.0f };
    bool m_hasPrevFollowPos = false;

    // 演出で位置を決めている間か（この間は車を追わない）
    bool m_isScripted = false;

    GameObject* m_followTarget = nullptr; ///< 追う GameObject（位置と向きを読む）

    CameraTuning m_tuning;          ///< 動き方の調整値（camera.json と開発用の ImGui から）
    float m_aspect = 16.0f / 9.0f;  ///< 画面の縦横比（画角を変えた時に投影を作り直すため）

    float m_prevCarYaw = 0.0f;      ///< 前フレームの車の向き（曲がる速さを求める）
    float m_cornerYaw = 0.0f;       ///< 曲がっている時に足している横の振り（ラジアン）
    float m_carYawRateDeg = 0.0f;   ///< 車が向きを変えている速さ（度/秒、調整画面に出す）
    float m_smoothedYawRateDeg = 0.0f; ///< 上のぶれをならしたもの（斜めの角度の目標に使う）
    float m_yawVelocity = 0.0f;     ///< 回り込みのばねの速度（ラジアン/秒）
    float m_cornerVelocity = 0.0f;  ///< 斜めの角度のばねの速度（ラジアン/秒）

    float m_speedRatio = 0.0f;      ///< 加速の効き（0〜1、調整画面に出す）
    bool m_isBoosting = false;      ///< ダッシュ中か（GameScene が毎フレーム渡す）
    float m_boostBlend = 0.0f;      ///< ダッシュの効き（0〜1。始まりと終わりをなめらかにする）
    bool m_isSpinning = false;      ///< スピン中か（GameScene が毎フレーム渡す。この間は車の向きを追わない）
    float m_currentFovDeg = 45.0f;  ///< 今の画角（度）

    /**
     * @brief 現在のヨーと距離から、視点・注視点・ビュー行列を組み立てる
     * @param followPos 追従対象の位置
     */
    void ApplyView(const DirectX::XMFLOAT3& followPos);

    /// @brief 今の画角で投影の行列を作り直す
    void ApplyProjection();

public:
    /**
     * @brief 透視投影の行列を作る
     * @param width 画面の幅（縦横比に使う）
     * @param height 画面の高さ
     */
    Camera(float width, float height);

    /**
    * @brief 追う GameObject を決める
    * @param target 追う相手（その位置と、Y軸の向きを追う）
    */
    void SetFollowTarget(GameObject* target);

    /**
     * @brief 追う相手へ近づける（追う相手が無い時は何もしない。固定のカメラは UpdateForEditor で置く）
     * @param dt 前のフレームからの経過時間（秒）
     */
    void Update(float dt);

    /**
     * @brief エディタ等で外部からカメラ位置を直接上書きするための関数
     */
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }
    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    const DirectX::XMFLOAT3& GetEye() const { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }
    const DirectX::XMFLOAT3& GetTarget() const { return m_target; }
    float& GetDistance() { return m_distance; }
    float GetDistance() const { return m_distance; }
    float& GetHeight() { return m_height; }
    float GetHeight() const { return m_height; }
    void SetView(DirectX::XMMATRIX view) { m_view = view; }

    /**
     * @brief 演出用に、位置と見る点を直接決める（EndScripted を呼ぶまで車を追わない）
     * @param eye カメラの位置
     * @param target 見る点
     */
    void SetScriptedPose(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    /// @brief 演出を終え、車の真後ろから追い始める
    void EndScripted();

    // 動き方の調整値（開発用の ImGui がその場で書き換え、camera.json に保存する）
    CameraTuning& GetTuning() { return m_tuning; }
    const CameraTuning& GetTuning() const { return m_tuning; }

    /// @brief ダッシュ中かを伝える（毎フレーム、カメラの Update の前に呼ぶ）
    void SetBoosting(bool isBoosting) { m_isBoosting = isBoosting; }

    /**
     * @brief スピン中かを伝える（毎フレーム、カメラの Update の前に呼ぶ）
     * @details スピン中は車の向きを追わず、回り始めた時の向きのまま車の位置だけ追う（車がくるくる回るのが見える）。
     *          終わったら、いつものばねで車の真後ろへ回り込む
     */
    void SetSpinning(bool isSpinning) { m_isSpinning = isSpinning; }

    // 調整画面に出す今の値
    float GetSpeedRatio() const { return m_speedRatio; }
    float GetCarYawRateDeg() const { return m_carYawRateDeg; }
    float GetCornerYawDeg() const { return DirectX::XMConvertToDegrees(m_cornerYaw); }
    float GetBoostBlend() const { return m_boostBlend; }
    float GetCurrentFovDeg() const { return m_currentFovDeg; }
    float GetCurrentDistance() const { return m_currentDistance; }

    /**
     * @brief カメラの現在の回転角度（Yaw）を強制的に上書きする
     */
    void SetCurrentYaw(float yaw) { m_currentYaw = yaw; }

    /**
     * @brief 目標の座標と角度へ、補間を無視して一瞬でワープする
     * @details シーン開始時にカメラが遠くから飛んでくるバグを防ぎます。
     */
    void SnapToTarget();
};