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
#include "Engine/Utility/CollisionDetector.h"

#include <cstdint>
#include <vector>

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

        // 判定の箱の大きさ（自分の画面の判定にだけ効く。良い値が見つかったら初期値に書く）
        float halfLength = 140.0f;  ///< 前後の半分の長さ
        float halfWidth = 70.0f;    ///< 左右の半分の幅
        float remoteMargin = 10.0f; ///< 他車の箱だけ大きくする量（予測の誤差を吸収する）

        bool isBoxVisible = false;  ///< 判定の箱を画面に描くか（開発用）
    };

    /// @brief 弾かれ方の設定（開発用の画面が書き換える）
    Tuning& GetTuning();

    /// @brief 保存先（ゲームの実行フォルダからの相対パス）
    inline constexpr const char* TUNING_PATH = "Asset/Config/car_collision.json";

    /**
     * @brief 弾かれ方と判定の箱の大きさを読む（レースの始めに呼ぶ）
     * @details ファイルが無い・形の違う項目は、今の値のまま残す（箱を表示するかは保存しない）
     * @return ファイルを読めたら true
     */
    bool LoadTuning(const char* path = TUNING_PATH);

    /**
     * @brief 弾かれ方と判定の箱の大きさを書く
     * @return 書けたら true
     */
    bool SaveTuning(const char* path = TUNING_PATH);

    /// @brief 最後の物理のステップで判定に使った箱（判定の箱を描くため）
    struct DebugBoxes
    {
        bool hasMyBox = false;
        OBB2D myBox{};
        float myY = 0.0f; ///< 描く高さ（判定は上から見た2Dなので、高さは表示のためだけ）
        /// 他車の箱と、当たったか
        struct Other
        {
            uint8_t id = 0;
            OBB2D box{};
            float y = 0.0f;
            bool isHit = false;
        };
        std::vector<Other> others;
        uint32_t lastHitMs = 0; ///< 最後に当たったステップの時刻（当たった色を少しの間残す）
        bool hasHit = false;
    };

    /// @brief 最後の物理のステップで判定に使った箱
    const DebugBoxes& GetDebugBoxes();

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