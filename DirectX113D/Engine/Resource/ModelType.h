/**
 * @file ModelType.h
 * @brief 共有可能なモデルデータをカプセル化するラッパークラス
 * @details ModelFactoryによって管理され、同一の3Dモデルを複数のGameObjectで共有するために使用されます。
 */
#pragma once
#include "Engine/Graphics/Model/Model.h"
#include <string>
#include <memory>

class ModelType
{
private:
    std::unique_ptr<Model> m_modeldata; ///< 実際の描画・頂点データを持つ実体

public:
    ModelType() = default;
    ModelType(ID3D11Device* device, const std::string& filepath);

    /**
     * @brief 内部で保持しているモデルデータの実体を取得する
     */
    Model* GetModelData() const;

    /**
     * @brief モデルデータの実体をセットする（ファクトリーでの生成時に使用）
     */
    void SetModelData(std::unique_ptr<Model> model);
};