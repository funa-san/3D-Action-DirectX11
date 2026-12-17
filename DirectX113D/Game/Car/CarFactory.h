/**
 * @file CarFactory.h
 * @brief 車両の生成と依存関係の構築を担当するファクトリークラス
 * @details
 * オブジェクトの生成と使用を分離するFactoryパターンを採用しています。
 * どの車も1台 = 1つの GameObjectで、CarModelComponentは共通。
 * 違うのは「動かす部品」だけなので、その組み合わせをここで決めます。
 * - 自車　　：CarController（入力と物理）＋ CarSoundComponent（走行音）
 * - 展示の車：TurntableComponent（その場で回す）
 * - 他車・リプレイの車：動かす部品を呼ぶ側が CreateDrivenCar に型で渡す（RemoteCarDrive・ReplayCarDrive）
 *
 * 他車とリプレイの車の動かす部品は、ここでは名指ししない。
 * ゲームの層の中で、車（Car）は他車（RemoteCar）とリプレイ（Replay）より下にあるので、
 * 下の Car が上の部品を知ると向きが逆になる。動かす部品の種類を増やしても、このクラスは変えなくてよい
 */
#pragma once
#include <d3d11.h>
#include <concepts>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Object/GameObject.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Domain/Car/CarPhysics.h"
#include "Domain/Car/RemotePrediction.h"

class IInputDevice;
class ISoundPlayer;

class CarFactory
{
public:
    /**
     * @brief プレイヤーが操作する車を1台作る
     * @details 動かす部品（CarController：入力と物理）、音の部品（CarSoundComponent）、見た目の部品を付ける
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param pose 物理が動かす姿勢
     * @param partTransforms 名前ごとのパーツの姿勢
     * @param clientId 自分のID（順位の決め方に使う）
     * @param input プレイヤーの操作を読む入力の窓口（車より長く生きるもの）
     * @param sound 走行音を鳴らす音の窓口（車より長く生きるもの）
     * @return 作った車（持ち主は受け取った側）
     */
    static std::unique_ptr<GameObject> CreatePlayerCar(
        ID3D11Device* device,
        TransformData* pose,
        std::map<std::string, TransformData>& partTransforms,
        uint8_t clientId,
        const IInputDevice& input,
        ISoundPlayer& sound
    );

    /**
     * @brief 動かす部品を呼ぶ側が決めて、車を1台作る（他車・リプレイの車）
     * @details 先に動かす部品を付け、その後に見た目の部品を付ける（見た目の部品は、動かす部品が決めた姿勢を読む）
     * @code
     * // 他車（RemoteCar から）
     * CarFactory::CreateDrivenCar<RemoteCarDrive>(device, parts, clientId, allScale, carParams, mode);
     * // リプレイの車（ReplayScene から。frames は車より長く残しておく）
     * CarFactory::CreateDrivenCar<ReplayCarDrive>(device, parts, frames, allScale);
     * @endcode
     * @tparam Drive 動かす部品（Component の派生）
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param parts 車体と各タイヤの、車の中での姿勢
     * @param driveArgs 動かす部品のコンストラクタにそのまま渡す引数
     * @return 作った車（持ち主は受け取った側）
     */
    template <class Drive, class... DriveArgs>
        requires std::derived_from<Drive, Component>
    static std::unique_ptr<GameObject> CreateDrivenCar(
        ID3D11Device* device,
        const CarPartsTransforms& parts,
        DriveArgs&&... driveArgs)
    {
        auto car = std::make_unique<GameObject>();
        car->AddComponent<Drive>(std::forward<DriveArgs>(driveArgs)...);
        AddCarModel(*car, device, parts);
        return car;
    }

    /**
     * @brief 展示用の車（タイトル・ロビー）を1台作る
     * @details 1台 = 1つの GameObject。「その場で回す部品」と「見た目の部品」を付ける
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param allOffset 車全体の姿勢（向きと大きさだけ使う）
     * @param partTransforms 名前ごとのパーツの姿勢（transform.json の中身）
     * @return 作った車（持ち主は受け取った側）
     */
    static std::unique_ptr<GameObject> CreateShowroomCar(
        ID3D11Device* device,
        const TransformData& allOffset,
        const std::map<std::string, TransformData>& partTransforms
    );

private:
    /**
     * @brief どの車にも共通の見た目の部品（車体とタイヤのモデル）を付ける
     * @param car 付ける車
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param parts 車体と各タイヤの、車の中での姿勢
     */
    static void AddCarModel(GameObject& car, ID3D11Device* device, const CarPartsTransforms& parts);
};