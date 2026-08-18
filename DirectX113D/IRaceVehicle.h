#pragma once
#include <DirectXMath.h>
#include <cstdint>

/**
 * @class IRaceVehicle
 * @brief レースに参加する全車両の共通インターフェース
 * @details 自車（CarController）と他車（NetworkCar）を同一視し、
 * 順位計算や進行度判定などのレースロジックをポリモーフィズムを用いて共通化します。
 */
class IRaceVehicle
{
public:
    virtual ~IRaceVehicle() = default;

    /**
     * @brief 車両のフロントバンパーのワールド座標を取得する
     * @return DirectX::XMFLOAT3 バンパーの中心座標
     */
    virtual DirectX::XMFLOAT3 GetFrontBumperPos() const = 0;

    /**
     * @brief 現在の仮想ラップ数（順位計算用の内部ラップ）を取得する
     * @return int 仮想ラップ数
     */
    virtual int GetVirtualLap() const = 0;

    /**
     * @brief 車両を一意に識別するネットワークIDを取得する
     * @return uint8_t クライアントID
     */
    virtual uint8_t GetId() const = 0;
};