#include "ModelFactory.h"
#include <utility>

ModelFactory& ModelFactory::Instance() {
    static ModelFactory instance;
    return instance;
}

ModelType* ModelFactory::GetType(ID3D11Device* device, const std::string& filepath)
{
    if (m_types.count(filepath) > 0) return m_types[filepath].get();

    auto newType = std::make_unique<ModelType>();
    auto model = std::make_unique<Model>();

    bool success = false;
    if (filepath.substr(0, 6) == "#Plane")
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