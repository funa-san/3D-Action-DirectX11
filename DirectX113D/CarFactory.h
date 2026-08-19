/**
 * @file CarFactory.h
 * @brief 車両の生成と依存関係の構築を担当するファクトリークラス
 * @details
 * オブジェクトの生成と使用を分離するFactoryパターンを採用しています。
 * GameSceneが複雑な生成ロジックを知らなくても、完成した車をポンと受け取れるようにします。
 */
#pragma once
#include <d3d11.h>
#include <vector>
#include <map>
#include <memory>
#include <string>
#include <PxPhysicsAPI.h>

#include "GameObject.h"
#include "CarController.h"
#include "GameScene.h" 

class CarFactory
{
public:
    /**
     * @brief プレイヤー操作用の車両一式を生成し、セットアップ済みのコントローラーを返す
     *
     * @param device D3D11デバイス（モデル等の初期化用）
     * @param outGameObjects 生成されたパーツ（車体、タイヤ等）の格納先リスト
     * @param outTransforms 各パーツのトランスフォームデータの格納先マップ
     * @param allOffset 車両全体のルートとなるオフセット座標
     * @param outCarActor 生成されたPhysXの剛体アクターの格納先ポインタ
     * @return std::shared_ptr<CarController> 初期化と依存注入が完了したコントローラー
     */
    static std::shared_ptr<CarController> CreatePlayerCar(
        ID3D11Device* device,
        std::vector<std::unique_ptr<GameObject>>& outGameObjects,
        std::map<std::string, TransformData>& outTransforms,
        TransformData* allOffset,
        physx::PxRigidDynamic** outCarActor
    );
};