/**
 * @file CarFactory.h
 * @brief 車両の生成と依存関係の構築を担当するファクトリークラス
 * @details
 * オブジェクトの生成と使用を分離するFactoryパターンを採用しています。
 * どの車も「1台 = 1つの GameObject」で、見た目の部品（CarModelComponent）は共通。
 * 違うのは「動かす部品」だけなので、その組み合わせをここで決めます。
 */
#pragma once
#include <d3d11.h>
#include <map>
#include <memory>
#include <string>

#include "GameObject.h"
#include "TransformData.h"

class CarFactory
{
public:
    /**
     * @brief プレイヤーが操作する車を1台作る
     * @details 動かす部品（CarController：入力と物理）と、見た目の部品を付ける
     * @param device D3D11デバイス（モデルの読み込み用）
     * @param pose 物理が動かす姿勢（持ち主は呼び出し側。スタート位置に置いてから渡す）
     * @param partTransforms 名前ごとのパーツの姿勢（無いパーツは既定の姿勢で足す。保存した時に項目が残るように）
     * @return 作った車（持ち主は受け取った側）
     */
    static std::unique_ptr<GameObject> CreatePlayerCar(
        ID3D11Device* device,
        TransformData* pose,
        std::map<std::string, TransformData>& partTransforms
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