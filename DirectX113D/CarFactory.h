#pragma once
#include <d3d11.h>
#include <vector>
#include <map>
#include <memory>
#include <string>
#include <PxPhysicsAPI.h>

#include "GameObject.h"
#include "CarController.h"
#include "GameScene.h" // TransformData を使うため

class CarFactory
{
public:
    // プレイヤーの車を生成し、セットアップ済みのCarControllerを返す
    static std::shared_ptr<CarController> CreatePlayerCar(
        ID3D11Device* device,
        std::vector<std::unique_ptr<GameObject>>& outGameObjects,
        std::map<std::string, TransformData>& outTransforms,
        TransformData* allOffset,
        physx::PxRigidDynamic** outCarActor // GameSceneでまだ使うため、アクターのアドレスをもらう
    );
};