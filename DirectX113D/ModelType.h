#pragma once
#include "Model.h"
#include <string>
#include <memory>

class ModelType
{
private:
    std::unique_ptr<Model> m_modeldata;
public:
    ModelType() = default; // 追加：空のタイプを作成可能にする
    ModelType(ID3D11Device* device, const std::string& filepath);
    Model* GetModelData() const;
    void SetModelData(std::unique_ptr<Model> model); // 追加
};