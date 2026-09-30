#include "CarFactory.h"
#include "ModelFactory.h"
#include "CarModelComponent.h"
#include "CarPartsTransforms.h"
#include "TurntableComponent.h"

namespace
{
    // 車のモデル（どの車も同じものを使う）
    constexpr const char* CAR_BODY_MODEL_PATH = "Asset/Model/Carbody.mymesh";
    constexpr const char* CAR_WHEEL_MODEL_PATH = "Asset/Model/wheel.mymesh";
}


PlayerCarParts CarFactory::CreatePlayerCar(
    ID3D11Device* device,
    std::vector<std::unique_ptr<GameObject>>& outGameObjects,
    std::map<std::string, TransformData>& outTransforms,
    TransformData* allOffset)
{
    // 描画用（DirectX）の3Dモデルデータの生成と登録
    ModelType* playerCar = ModelFactory::Instance().GetType(device, CAR_BODY_MODEL_PATH);
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, CAR_WHEEL_MODEL_PATH);

    // 車体の生成
    outGameObjects.push_back(std::make_unique<GameObject>(playerCar));
    if (outTransforms.find("Car") == outTransforms.end()) {
        outTransforms["Car"] = TransformData();
    }

    // 4つのホイールを生成
    std::string wheelNames[] = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" };
    for (int i = 0; i < 4; i++) {
        outGameObjects.push_back(std::make_unique<GameObject>(wheelModel));
        if (outTransforms.find(wheelNames[i]) == outTransforms.end()) {
            outTransforms[wheelNames[i]] = TransformData();
        }
    }

    // 生成した5つのパーツを名前付きでまとめる
    // インデックス計算をこの関数の内側だけに閉じ込めるのが目的
    const size_t baseIdx = outGameObjects.size() - 5;

    PlayerCarParts parts;
    parts.body = outGameObjects[baseIdx + 0].get();
    parts.wheelFL = outGameObjects[baseIdx + 1].get();
    parts.wheelFR = outGameObjects[baseIdx + 2].get();
    parts.wheelRL = outGameObjects[baseIdx + 3].get();
    parts.wheelRR = outGameObjects[baseIdx + 4].get();

    // std::map は要素を追加してもポインタが無効化されないため参照を保持
    parts.bodyTransform = &outTransforms["Car"];
    parts.wheelFLTransform = &outTransforms["Wheel_FL"];
    parts.wheelFRTransform = &outTransforms["Wheel_FR"];
    parts.wheelRLTransform = &outTransforms["Wheel_RL"];
    parts.wheelRRTransform = &outTransforms["Wheel_RR"];

    // コントローラーの作成と依存性の注入
    parts.controller = std::make_shared<CarController>();
    parts.controller->Init(allOffset);

    return parts;
}

std::unique_ptr<GameObject> CarFactory::CreateShowroomCar(
    ID3D11Device* device,
    const TransformData& allOffset,
    const std::map<std::string, TransformData>& partTransforms)
{
    ModelType* bodyModel = ModelFactory::Instance().GetType(device, CAR_BODY_MODEL_PATH);
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, CAR_WHEEL_MODEL_PATH);

    // 展示の車は原点に置く（all_offset の位置はレースで最後にいた場所なので、向きと大きさだけ使う）
    TransformData placement = allOffset;
    placement.posX = 0.0f;
    placement.posY = 0.0f;
    placement.posZ = 0.0f;

    // 動かす部品（その場で回す）と、見た目の部品を付ける
    auto car = std::make_unique<GameObject>();
    car->AddComponent<TurntableComponent>(placement);
    car->AddComponent<CarModelComponent>(bodyModel, wheelModel, MakeCarPartsTransforms(partTransforms));
    return car;
}