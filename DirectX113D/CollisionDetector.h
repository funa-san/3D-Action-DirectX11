#pragma once
#include <DirectXMath.h>
#include <cmath>

/**
 * @brief 2D平面（XZ平面）における有向境界ボックス (Oriented Bounding Box) を表す構造体
 *
 * 車体などの長方形の当たり判定に使用します。Y軸（高さ）は無視し、
 * 上から見下ろした2D平面での判定を行うことで処理負荷を極限まで軽減します。
 */
struct OBB2D {
    DirectX::XMFLOAT2 center;   /**< ボックスの中心ワールド座標 (X, Z) */
    DirectX::XMFLOAT2 axis[2];  /**< ローカル座標系の方向ベクトル [0]:右方向(X), [1]:前方向(Z) */
    float extents[2];           /**< ボックスの半分のサイズ（ハーフエクステント） [0]:幅の半分, [1]:長さの半分 */
};

/**
 * @brief 当たり判定（コリジョン）の計算を提供するユーティリティクラス
 *
 * 状態を持たない計算専用クラスのため、インスタンス化せずに
 * 静的関数（static）としてどこからでも呼び出せるように設計されています。
 */
class CollisionDetector
{
public:
    /**
     * @brief 座標、角度、サイズからOBB2D構造体を生成する
     *
     * @param posX 中心のX座標
     * @param posZ 中心のZ座標
     * @param rotY_Deg Y軸の回転角度（度数法 / Degree）
     * @param halfWidth 横幅の半分（X軸方向のハーフエクステント）
     * @param halfLength 長さの半分（Z軸方向のハーフエクステント）
     * @return OBB2D 計算・生成されたOBBデータ
     */
    static OBB2D CreateOBB2D(float posX, float posZ, float rotY_Deg, float halfWidth, float halfLength);

    /**
     * @brief 分離軸定理 (Separating Axis Theorem: SAT) を用いて2つのOBBが交差しているか判定する
     *
     * @param a 判定対象のOBB 1
     * @param b 判定対象のOBB 2
     * @return true 2つのOBBが衝突（交差）している場合
     * @return false 衝突していない（隙間が存在する）場合
     */
    static bool CheckOBBCollision(const OBB2D& a, const OBB2D& b);
};