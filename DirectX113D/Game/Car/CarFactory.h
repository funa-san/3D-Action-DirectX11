/**
 * @file CarFactory.h
 * @brief 車両の生成と依存関係の構築を担当するファクトリークラス
 * @details
 * オブジェクトの生成と使用を分離するFactoryパターンを採用しています。
 * どの車も1台 = 1つの GameObjectで、CarModelComponentは共通。
 * 違うのは「動かす部品」だけなので、その組み合わせをここで決めます。
 * - 自車　　：CarController（入力と物理）＋ CarSoundComponent（走行音）
 * - 他車　　：RemoteCarDrive（受信した状態の先読み）
 * - 展示の車：TurntableComponent（その場で回す）
 */
#pragma once
#include <d3d11.h>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Object/GameObject.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Domain/Car/CarPhysics.h"
#include "Domain/Car/RemotePrediction.h"
#include "Game/Replay/ReplayData.h"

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
     * @brief 他プレイヤーの車を1台作る
     * @details 動かす部品（RemoteCarDrive：受信した状態の先読み）と、見た目の部品を付ける
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param clientId 持ち主のID
     * @param allScale 車全体の拡大率（自車と同じ大きさにする）
     * @param parts 車体と各タイヤの、車の中での姿勢
     * @param carParams 物理の先読みに使う車の性能
     * @param predictionMode 表示に使う先読みの方式
     * @return 作った車（持ち主は受け取った側）
     */
    static std::unique_ptr<GameObject> CreateRemoteCar(
        ID3D11Device* device,
        uint8_t clientId,
        float allScale,
        const CarPartsTransforms& parts,
        const CarPhysicsParams& carParams,
        RemotePrediction::Mode predictionMode
    );

    /**
     * @brief リプレイで、記録した自車の動きをなぞる車を1台作る
     * @details 動かす部品（ReplayCarDrive：記録の補間）と、見た目の部品を付ける
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param frames 記録した自車（持ち主は呼び出し側。車より長く残しておく）
     * @param allScale 車全体の拡大率
     * @param parts 車体と各タイヤの、車の中での姿勢
     * @return 作った車（持ち主は受け取った側）
     */
    static std::unique_ptr<GameObject> CreateReplayCar(
        ID3D11Device* device,
        const std::vector<ReplayCarFrame>& frames,
        float allScale,
        const CarPartsTransforms& parts
    );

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
};