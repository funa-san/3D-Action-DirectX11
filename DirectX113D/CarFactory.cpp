#include "CarFactory.h"
#include "ModelFactory.h"

PlayerCarParts CarFactory::CreatePlayerCar(
    ID3D11Device* device,
    std::vector<std::unique_ptr<GameObject>>& outGameObjects,
    std::map<std::string, TransformData>& outTransforms,
    TransformData* allOffset)
{
    // 描画用（DirectX）の3Dモデルデータの生成と登録
    ModelType* playerCar = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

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

    parts.controller->SetCarObjects(
        parts.body, parts.bodyTransform,
        parts.wheelFL, parts.wheelFLTransform,
        parts.wheelFR, parts.wheelFRTransform,
        parts.wheelRL, parts.wheelRLTransform,
        parts.wheelRR, parts.wheelRRTransform
    );

    return parts;
}