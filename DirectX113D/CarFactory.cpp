#include "CarFactory.h"
#include "PhysicsManager.h"
#include "ModelFactory.h"

std::shared_ptr<CarController> CarFactory::CreatePlayerCar(
    ID3D11Device* device,
    std::vector<std::unique_ptr<GameObject>>& outGameObjects,
    std::map<std::string, TransformData>& outTransforms,
    TransformData* allOffset,
    physx::PxRigidDynamic** outCarActor)
{
    physx::PxPhysics* physics = PhysicsManager::Instance().GetPhysics();
    physx::PxScene* scene = PhysicsManager::Instance().GetScene();

    physx::PxRigidDynamic* carActor = nullptr;

    // PhysXの車の当たり判定セットアップ
    if (physics && scene)
    {
        physx::PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);

        // 車体 ＋ 4つのタイヤの複合ボディを作る
        physx::PxTransform carPose(physx::PxVec3(0.0f, 100.0f, 0.0f));
        carActor = physics->createRigidDynamic(carPose);

        // 車体の箱
        physx::PxBoxGeometry boxGeom(physx::PxVec3(1.0f, 0.4f, 2.0f));
        physx::PxShape* boxShape = physics->createShape(boxGeom, *material);
        boxShape->setLocalPose(physx::PxTransform(physx::PxVec3(0.0f, 0.8f, 0.0f))); // 箱の中心を高さ0.8mに
        carActor->attachShape(*boxShape);
        boxShape->release(); // くっつけたらShape単体のメモリは手放す

        // 4つのタイヤを作る
        physx::PxSphereGeometry wheelGeom(0.35f);
        physx::PxVec3 wheelPos[4] = {
            physx::PxVec3(-0.9f, 0.35f,  1.4f), // 左前
            physx::PxVec3(0.9f, 0.35f,  1.4f), // 右前
            physx::PxVec3(-0.9f, 0.35f, -1.4f), // 左後
            physx::PxVec3(0.9f, 0.35f, -1.4f)  // 右後
        };

        for (int i = 0; i < 4; i++) {
            physx::PxShape* wheelShape = physics->createShape(wheelGeom, *material);
            wheelShape->setLocalPose(physx::PxTransform(wheelPos[i]));
            carActor->attachShape(*wheelShape);
            wheelShape->release();
        }

        // 重さを1000kgに設定
        physx::PxRigidBodyExt::updateMassAndInertia(*carActor, 1000.0f);
        carActor->setActorFlag(physx::PxActorFlag::eVISUALIZATION, true);
        scene->addActor(*carActor);
    }

    if (outCarActor) *outCarActor = carActor;

    // 3Dモデルの生成と登録
    ModelType* playerCar = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    // 車体の生成
    outGameObjects.push_back(std::make_unique<GameObject>(playerCar));
    if (outTransforms.find("Car") == outTransforms.end()) {
        outTransforms["Car"] = TransformData();
    }

    // ホイールを生成
    std::string wheelNames[] = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" };
    for (int i = 0; i < 4; i++) {
        outGameObjects.push_back(std::make_unique<GameObject>(wheelModel));
        if (outTransforms.find(wheelNames[i]) == outTransforms.end()) {
            outTransforms[wheelNames[i]] = TransformData();
        }
    }

    // コントローラーの作成と手足の登録
    auto carController = std::make_shared<CarController>();
    carController->Init(carActor, allOffset);

    // 追加された5つのGameObjectを取得してコントローラーに渡す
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