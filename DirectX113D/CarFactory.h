/**
 * @file CarFactory.h
 * @brief 車両の生成と依存関係の構築を担当するファクトリークラス
 * @details
 * オブジェクトの生成と使用を分離するFactoryパターンを採用しています。
 * GameSceneが複雑な生成ロジックを知らなくても、完成した車を受け取れるようにします。
 */
#pragma once
#include <d3d11.h>
#include <vector>
#include <map>
#include <memory>
#include <string>

#include "GameObject.h"
#include "CarController.h"

 /**
  * @struct PlayerCarParts
  * @brief 生成された車の各パーツへの参照をまとめた構造体
  * @details
  * 呼び出し側が「配列の何番目が右前輪か」を知らなくて済むようにするための返り値です。
  * インデックス計算で取り出す方式は、ファクトリ側の生成順を変えた際に
  * 呼び出し側が無言で壊れるため、名前でアクセスできる形にしています。
  */
struct PlayerCarParts
{
    std::shared_ptr<CarController> controller;

    // 各パーツの実体（描画対象）
    GameObject* body = nullptr;
    GameObject* wheelFL = nullptr;
    GameObject* wheelFR = nullptr;
    GameObject* wheelRL = nullptr;
    GameObject* wheelRR = nullptr;

    // 各パーツのローカル姿勢データ
    TransformData* bodyTransform = nullptr;
    TransformData* wheelFLTransform = nullptr;
    TransformData* wheelFRTransform = nullptr;
    TransformData* wheelRLTransform = nullptr;
    TransformData* wheelRRTransform = nullptr;
};

class CarFactory
{
public:
    /**
     * @brief プレイヤー操作用の車両一式を生成し、各パーツへの参照を返す
     *
     * @param device D3D11デバイス（モデル等の初期化用）
     * @param outGameObjects 生成されたパーツ（車体、タイヤ等）の格納先リスト
     * @param outTransforms 各パーツのトランスフォームデータの格納先マップ
     * @param allOffset 車両全体のルートとなるオフセット座標
     * @return PlayerCarParts コントローラーと各パーツへの参照
     */
    static PlayerCarParts CreatePlayerCar(
        ID3D11Device* device,
        std::vector<std::unique_ptr<GameObject>>& outGameObjects,
        std::map<std::string, TransformData>& outTransforms,
        TransformData* allOffset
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