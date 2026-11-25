#include "Engine/Resource/ModelType.h"

ModelType::ModelType(ID3D11Device* device, const std::string& filepath)
{
    m_modeldata = std::make_unique<Model>();

    // ロードに失敗した場合はポインタをリセットする
    if (!m_modeldata->Init(device, filepath))
    {
        m_modeldata.reset();
    }
}

Model* ModelType::GetModelData() const
{
    return m_modeldata.get();
}

void ModelType::SetModelData(std::unique_ptr<Model> model)
{
    m_modeldata = std::move(model);
}