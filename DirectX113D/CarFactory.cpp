#include "CarFactory.h"
#include "ModelFactory.h"

std::shared_ptr<CarController> CarFactory::CreatePlayerCar(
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

    // コントローラーの作成と依存性の注入
    auto carController = std::make_shared<CarController>();
    carController->Init(allOffset); // PhysXのアクターを渡す処理を削除

    // リストに追加された最新の5つのGameObjectをコントローラーに登録
    size_t baseIdx = outGameObjects.size() - 5;
    carController->SetCarObjects(
        outGameObjects[baseIdx].get(), &outTransforms["Car"],
        outGameObjects[baseIdx + 1].get(), &outTransforms["Wheel_FL"],
        outGameObjects[baseIdx + 2].get(), &outTransforms["Wheel_FR"],
        outGameObjects[baseIdx + 3].get(), &outTransforms["Wheel_RL"],
        outGameObjects[baseIdx + 4].get(), &outTransforms["Wheel_RR"]
    );

    return carController;
}