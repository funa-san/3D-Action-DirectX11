#include "Game/Car/CarFactory.h"
#include "Engine/Resource/ModelFactory.h"
#include "Game/Car/CarController.h"
#include "Game/Car/CarSoundComponent.h"
#include "Game/Car/CarModelComponent.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Game/RemoteCar/RemoteCarDrive.h"
#include "Game/Replay/ReplayCarDrive.h"
#include "Game/Car/TurntableComponent.h"

#include <initializer_list>

namespace
{
    // 車のモデル（どの車も同じものを使う）
    constexpr const char* CAR_BODY_MODEL_PATH = "Asset/Model/Carbody.mymesh";
    constexpr const char* CAR_WHEEL_MODEL_PATH = "Asset/Model/wheel.mymesh";
}

std::unique_ptr<GameObject> CarFactory::CreatePlayerCar(
    ID3D11Device* device,
    TransformData* pose,
    std::map<std::string, TransformData>& partTransforms,
    uint8_t clientId,
    const IInputDevice& input,
    ISoundPlayer& sound)
{
    ModelType* bodyModel = ModelFactory::Instance().GetType(device, CAR_BODY_MODEL_PATH);
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, CAR_WHEEL_MODEL_PATH);

    // 保存した時にパーツの項目が必ず書かれるよう、無いパーツは既定の姿勢で足しておく
    for (const char* name : { CarPartNames::BODY, CarPartNames::WHEEL_FL, CarPartNames::WHEEL_FR,
                              CarPartNames::WHEEL_RL, CarPartNames::WHEEL_RR })
    {
        partTransforms.try_emplace(name);
    }

    // 動かす部品（入力と物理）、音の部品、見た目の部品を付ける
    auto car = std::make_unique<GameObject>();
    CarController* controller = car->AddComponent<CarController>(pose, clientId);
    controller->SetInputStrategy(std::make_unique<PlayerInput>(input)); // 最初はプレイヤーが操作する
    car->AddComponent<CarSoundComponent>(controller, sound);
    car->AddComponent<CarModelComponent>(bodyModel, wheelModel, MakeCarPartsTransforms(partTransforms));

    // 最初のフレームから、カメラなど GameObject を見る部品が正しい位置を読めるようにする
    if (pose)
    {
        car->SetPos(pose->posX, pose->posY, pose->posZ);
        car->SetRot(
            DirectX::XMConvertToRadians(pose->rotX),
            DirectX::XMConvertToRadians(pose->rotY),
            DirectX::XMConvertToRadians(pose->rotZ));
    }
    return car;
}

std::unique_ptr<GameObject> CarFactory::CreateRemoteCar(
    ID3D11Device* device,
    uint8_t clientId,
    float allScale,
    const CarPartsTransforms& parts,
    const CarPhysicsParams& carParams,
    RemotePrediction::Mode predictionMode)
{
    ModelType* bodyModel = ModelFactory::Instance().GetType(device, CAR_BODY_MODEL_PATH);
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, CAR_WHEEL_MODEL_PATH);

    // 動かす部品と、見た目の部品を付ける
    // 先に動かす部品を付ける
    auto car = std::make_unique<GameObject>();
    car->AddComponent<RemoteCarDrive>(clientId, allScale, carParams, predictionMode);
    car->AddComponent<CarModelComponent>(bodyModel, wheelModel, parts);
    return car;
}

std::unique_ptr<GameObject> CarFactory::CreateReplayCar(
    ID3D11Device* device,
    const std::vector<ReplayCarFrame>& frames,
    float allScale,
    const CarPartsTransforms& parts)
{
    ModelType* bodyModel = ModelFactory::Instance().GetType(device, CAR_BODY_MODEL_PATH);
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, CAR_WHEEL_MODEL_PATH);

    // 動かす部品（記録をなぞる）と、見た目の部品を付ける
    auto car = std::make_unique<GameObject>();
    car->AddComponent<ReplayCarDrive>(frames, allScale);
    car->AddComponent<CarModelComponent>(bodyModel, wheelModel, parts);
    return car;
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