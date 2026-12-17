/**
 * @file RemoteCarCollision.h
 * @brief 自車と他車の当たり判定を行い、自車にだけ反応を適用する
 * @details
 * 各プレイヤーが自分の画面の位置関係で、自分の車だけを押し戻す。
 * 相手の通知を待たないので、回線の遅れやロスで衝突の手応えが変わらない。
 * 状態を持たない計算なので、クラスにせず関数にしている。
 */
#pragma once
#include "Engine/Utility/TransformData.h"
#include "Engine/Object/Component.h"
#include "Game/RemoteCar/RemoteCarManager.h"

class CarController;

namespace RemoteCarCollision
{
    /**
     * @brief ぶつかった時の弾かれ方（開発用の画面から走りながら変えられる）
     * @details
     * 弾いた速さは、横向きなら次のステップから横のグリップで削られる。
     * 横の速さが CarPhysics::SLIDE_THRESHOLD（5）を超えると「滑り出した後」の弱いグリップになるので、
     * 弾きをそれより大きくすると、ぶつかった車が横へ滑って離れていく。
     * 滑るかどうかは送った速度だけで決まるので、受け手のデッドレコニングも同じように滑らせて予想できる
     */
    struct Tuning
    {
        float restitution = 1.6f; ///< 近づく速さの何倍で弾くか
        float baseKnock = 6.0f;   ///< 近づく速さに関係なく足す弾き（1/60秒あたり。軽く触れただけでも手応えを出す）
    };

    /// @brief 弾かれ方の設定（開発用の画面が書き換える）
    Tuning& GetTuning();

    /**
     * @brief 自車と他車の当たり判定を行い、自車を押し戻す（物理の1ステップごとに呼ぶ）
     * @details
     * 他車は、このステップが表す時刻まで先読みし直した位置で判定する。
     * フレームの頭で求めた位置を使うと、自車より最大1ステップ未来の他車とぶつかることになり、
     * そのずれがフレームの区切り方で毎回変わる（同じぶつかり方でも、弾かれ方が変わってしまう）
     * @param localCar 自車
     * @param localPose 自車の姿勢（物理側。このステップを進めた後のもの）
     * @param remoteCars 他車の一覧（読むだけ）
     * @param step このステップの時間と、表す時刻
     */
    void Resolve(CarController& localCar, const TransformData& localPose,
        const RemoteCarManager::CarMap& remoteCars, const FixedStepInfo& step);
}