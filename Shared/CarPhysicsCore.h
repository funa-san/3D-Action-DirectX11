/**
 * @file CarPhysicsCore.h
 * @brief 車の物理の1ステップ（クライアントとサーバーが同じ式を使う）
 * @details
 * 自車の更新・他車の先読み（クライアント）と、届いた状態の確かめ（サーバー）が、同じ式で車を進めるためにここに置く。
 * サーバーは WSL の g++ でも `*.cpp` だけでビルドするので、ヘッダーだけで完結させ、DirectXMath も使わない。
 * JSON の読み書き・開発用の調整画面など、クライアントだけが使うものは Domain/Car/CarPhysics に残す。
 */
#pragma once
#include "ItemRules.h"

#include <cmath>
#include <cstdint>
#include <cstring>

/// @brief 車への操作（アクセル・ハンドル・サイドブレーキ・ダッシュ・スピン）
struct CarInputState
{
    float accel = 0.0f;      ///< アクセル量（1.0で前進、-1.0で後退）
    float turn = 0.0f;       ///< ハンドル操作量（-1.0で右、1.0で左）
    bool handbrake = false;  ///< サイドブレーキのON/OFF
    bool boost = false;      ///< ダッシュ中か（アイテムを使った時。操作と同じように送り、受け手も同じ式で予想する）
    bool spin = false;       ///< オイルでスピン中か（ほかの操作は効かない。ダッシュと同じく送り、受け手も同じ式で回す）
};

/**
 * @struct CarPhysicsParams
 * @brief 車の性能（car_physics.json の中身）
 * @details 全員が同じファイルを読むので、他車の先読みにも同じ値を使える
 */
struct CarPhysicsParams
{
    float acceleration = 0.5f;       ///< アクセル全開での1フレームあたりの加速量
    float maxSpeed = 50.0f;          ///< 最高速度（1フレームあたり）
    float turnSpeed = 1.5f;          ///< ハンドル全開での1フレームあたりの旋回量（度）
    float normalFriction = 0.95f;    ///< 横滑りの残り方（通常時）
    float driftFriction = 0.98f;     ///< 横滑りの残り方（滑り出した後）
    float handbrakeFriction = 0.90f; ///< 横滑りの残り方（サイドブレーキ中）
    float driftOversteer = 1.2f;     ///< サイドブレーキ中の曲がりの倍率
    float handbrakeDrag = 1.0f;      ///< 前への速さの残り方（サイドブレーキ中、1フレームあたり。1 なら減速しない）
};

/**
 * @struct CarPhysicsState
 * @brief 物理の1ステップが読み書きする車の状態
 * @details 次のステップに必要なのは位置・向き・速度だけ。
 * forwardSpeed と lateralSpeed は結果の記録で、次の計算には使わない
 */
struct CarPhysicsState
{
    float posX = 0.0f;         ///< 位置X
    float posZ = 0.0f;         ///< 位置Z
    float yawDeg = 0.0f;       ///< 車の向き（度）
    float velX = 0.0f;         ///< 速度X（1フレームあたり）
    float velZ = 0.0f;         ///< 速度Z（1フレームあたり）
    float forwardSpeed = 0.0f; ///< 前後方向の速さ（結果。前進で正、後退で負）
    float lateralSpeed = 0.0f; ///< 横滑りの速さ（結果。右へ滑ると正）
};

/**
 * @brief 公式の車の性能（Asset/Config/car_physics.json と同じ値）
 * @details
 * サーバーは JSON を読まないので、届いた状態を同じ物理で計算し直すための値をここに置く。
 * 入室の時に比べるハッシュ（CarPhysicsCore::HashParams）がこの値と同じ部屋だけ、サーバーは計算し直す。
 * car_physics.json を変えたら、ここも直す（食い違うと DriftTests の CarTuningMatchesJson が落ちる）
 */
constexpr CarPhysicsParams OFFICIAL_CAR_PARAMS = {
    .acceleration = 1.17f,
    .maxSpeed = 57.5f,
    .turnSpeed = 0.3f,
    .normalFriction = 0.837f,
    .driftFriction = 0.94f,
    .handbrakeFriction = 0.967f,
    .driftOversteer = 2.4f,
    .handbrakeDrag = 0.995f,
};

namespace CarPhysicsCore
{
    constexpr float SLIDE_THRESHOLD = 5.0f; ///< この横滑り速度を超えたらドリフト状態とみなす

    /**
     * @brief 車の性能からハッシュを作る
     * @details
     * 他車のデッドレコニングとサーバーの計算し直しは、相手も同じ性能で走る前提で同じ式を回す。
     * 入室の時にこの値を比べ、全員が同じ性能かをサーバーで確かめるのに使う。
     * ファイルの文字ではなく読んだ値から作るので、改行コードや書き方が違っても同じになる
     * @param params 車の性能
     * @return 値が同じなら、どの PC でも同じになる数
     */
    inline uint32_t HashParams(const CarPhysicsParams& params)
    {
        // 1バイトずつ混ぜて掛けるだけの軽いハッシュ。暗号用ではなく、設定の食い違いを見つけるためのもの
        constexpr uint32_t FNV_OFFSET_BASIS = 2166136261u;
        constexpr uint32_t FNV_PRIME = 16777619u;

        uint32_t hash = FNV_OFFSET_BASIS;

        // 構造体を丸ごと読むとパディングまで混ざりうるので、値を1つずつ決まった順に足す
        const auto add = [&hash](float value)
            {
                uint32_t bits = 0;
                std::memcpy(&bits, &value, sizeof(bits));
                for (int i = 0; i < 4; ++i)
                {
                    hash ^= (bits >> (i * 8)) & 0xFFu;
                    hash *= FNV_PRIME;
                }
            };

        add(params.acceleration);
        add(params.maxSpeed);
        add(params.turnSpeed);
        add(params.normalFriction);
        add(params.driftFriction);
        add(params.handbrakeFriction);
        add(params.driftOversteer);
        add(params.handbrakeDrag);
        return hash;
    }

    // 物理シミュレーション用の定数
    constexpr float AIR_RESISTANCE = 0.98f;
    constexpr float DIRT_SPEED_PENALTY = 0.94f;
    constexpr float DIRT_LATERAL_FRICTION = 0.995f;
    constexpr float MIN_TURN_SPEED = 0.5f;
    constexpr float VELOCITY_LIMIT_PENALTY = 0.95f;

    constexpr float PI = 3.141592654f; ///< DirectX の XM_PI と同じ値（度からラジアンへの変換の結果を変えないため）

    /**
     * @brief 標準ライブラリの sin・cos（クライアントもサーバーもこれを使う）
     * @details 以前は DirectXMath の XMScalarSinCos（多項式で近づける速い計算）を使っていた。
     * サーバーは Linux でも動くので標準に揃えた。差は 1e-6 程度で、量子化（位置 1）よりずっと小さい（CarPhysicsTests で確かめている）
     */
    struct StdSinCos
    {
        void operator()(float radians, float& s, float& c) const
        {
            s = std::sin(radians);
            c = std::cos(radians);
        }
    };

    /**
     * @brief 車の状態を1ステップ進める（引数だけから結果を求める関数）
     * @tparam SinCos sin・cos の求め方（テストで以前の計算と比べるためだけに差し替える。普段は既定のまま）
     * @param params 車の性能
     * @param state 今の状態
     * @param input 操作
     * @param isOnRoad 道路上か（外ならダートの減速と滑り）
     * @param dt 進める時間（秒）
     * @param sinCos sin・cos の求め方
     * @return 進めた後の状態
     */
    template <typename SinCos = StdSinCos>
    CarPhysicsState Step(const CarPhysicsParams& params, const CarPhysicsState& state,
        const CarInputState& input, bool isOnRoad, float dt, SinCos sinCos = {})
    {
        CarPhysicsState next = state;

        // 60FPSを基準とした経過フレーム数
        const float frames = dt * 60.0f;

        // 現在の向いている方向に基づくローカル軸を算出
        // 車のモデルは yaw の向き (sin, cos) に後ろを向けているので、車の前はその逆になる
        const float radY = state.yawDeg * (PI / 180.0f);
        float s, c;
        sinCos(radY, s, c);
        const float forwardX = -s, forwardZ = -c; // 車の前
        const float rightX = -c, rightZ = s;      // 車の右

        // ダッシュ中はアクセル全開（+1 が前進）を BOOST_ACCEL_SCALE 倍にし、最高速も上げる
        // 倍率は ItemRules.h にあり、受け手のデッドレコニングも同じ式を回すので、他車のダッシュも同じように予想できる
        // スピン中はアクセルが効かない（スピンも ItemRules.h の値で回すので、受け手の先読みも同じ式で回る）
        const float accelInput = input.spin ? 0.0f : (input.boost ? BOOST_ACCEL_SCALE : input.accel);
        const float maxSpeed = input.boost ? params.maxSpeed * BOOST_MAX_SPEED_SCALE : params.maxSpeed;

        // アクセル入力によるワールド速度の加算（加速量は経過時間に比例する）
        next.velX += forwardX * accelInput * params.acceleration * frames;
        next.velZ += forwardZ * accelInput * params.acceleration * frames;

        // 速度ベクトルを進行方向と側面方向に分解する
        float forwardSpeed = (next.velX * forwardX) + (next.velZ * forwardZ);
        float lateralSpeed = (next.velX * rightX) + (next.velZ * rightZ);

        // エフェクト側から滑り具合を参照できるように記録しておく
        next.lateralSpeed = lateralSpeed;

        // 毎フレームx倍型の減衰は frames 乗にする。
        // こうするとフレームレートが変わっても、同じ時間で同じだけ減衰する
        forwardSpeed *= std::pow(AIR_RESISTANCE, frames);

        // 路面状況と入力に応じた横方向の摩擦係数の決定
        float lateralFriction = params.normalFriction;
        if (!isOnRoad)
        {
            forwardSpeed *= std::pow(DIRT_SPEED_PENALTY, frames); // ダート時は泥に足を取られて減速する
            lateralFriction = DIRT_LATERAL_FRICTION;              // 横方向には氷上のように滑る
        }
        if (input.handbrake)
        {
            lateralFriction = params.handbrakeFriction; // サイドブレーキによる強制的なスライド
            forwardSpeed *= std::pow(params.handbrakeDrag, frames); // 後輪が止まる分、前への速さも落ちる
        }
        else if (std::abs(lateralSpeed) > SLIDE_THRESHOLD)
        {
            lateralFriction = params.driftFriction; // 速度が閾値を超えたら滑り続ける（慣性ドリフト）
        }

        lateralSpeed *= std::pow(lateralFriction, frames);

        if (input.spin)
        {
            // オイルでスピン：ハンドルは効かず、車がくるくる回りながら、前にも横にも速さを失う
            forwardSpeed *= std::pow(OIL_SPIN_SPEED_KEEP, frames);
            lateralSpeed *= std::pow(OIL_SPIN_SPEED_KEEP, frames);
            next.yawDeg += OIL_SPIN_DEG_PER_SEC * dt;
        }
        // ステアリング操作（一定の速度が出ていないと曲がれない仕様）
        // 旋回量も経過時間に比例させる
        else if (std::abs(forwardSpeed) > MIN_TURN_SPEED)
        {
            // turn は +1 が左。前進中は yaw を減らすと左へ曲がるので -1、後退時は逆ハンドルになるよう +1
            const float turnPower = (forwardSpeed > 0.0f) ? -1.0f : 1.0f;
            const float driftOversteer = (input.handbrake) ? params.driftOversteer : 1.0f;
            next.yawDeg += input.turn * params.turnSpeed * turnPower * driftOversteer * frames;
        }

        // 個別に計算した速度ベクトルを再度ワールド空間(X, Z)のベクトルに合成する
        next.velX = (forwardSpeed * forwardX) + (lateralSpeed * rightX);
        next.velZ = (forwardSpeed * forwardZ) + (lateralSpeed * rightZ);

        // 最高速度の制限処理
        const float currentSpeedSq = next.velX * next.velX + next.velZ * next.velZ;
        if (currentSpeedSq > maxSpeed * maxSpeed)
        {
            const float limitDecay = std::pow(VELOCITY_LIMIT_PENALTY, frames);
            next.velX *= limitDecay;
            next.velZ *= limitDecay;
        }

        // 移動距離は経過時間に比例する
        next.posX += next.velX * frames;
        next.posZ += next.velZ * frames;
        next.forwardSpeed = forwardSpeed;
        return next;
    }
}
