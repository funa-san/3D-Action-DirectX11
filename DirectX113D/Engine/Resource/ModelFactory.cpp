#include "Engine/Resource/ModelFactory.h"
#include <utility>

ModelFactory& ModelFactory::Instance() {
    static ModelFactory instance;
    return instance;
}

ModelType* ModelFactory::GetType(ID3D11Device* device, const std::string& filepath)
{
    // すでに読み込み済みの場合はキャッシュから返す
    auto it = m_types.find(filepath);
    if (it != m_types.end())
    {
        return it->second.get();
    }

    auto newType = std::make_unique<ModelType>();
    auto model = std::make_unique<Model>();

    bool success = false;
    if (filepath.starts_with("#Plane"))
    {
        std::string texPath = "";
        // "#Plane:パス" の形式ならパスを抽出
        if (filepath.find(":") != std::string::npos)
        {
            texPath = filepath.substr(7);
        }
        success = model->CreatePlane(device, texPath);
    }
    else
    {
        success = model->Init(device, filepath);
    }

    if (success)
    {
        newType->SetModelData(std::move(model));
        ModelType* ptr = newType.get();
        m_types[filepath] = std::move(newType);
        return ptr;
    }
    return nullptr;
}