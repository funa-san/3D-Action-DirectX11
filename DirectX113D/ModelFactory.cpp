#include "ModelFactory.h"
#include "SceneManager.h"

ModelFactory& ModelFactory::Instance()
{
	static ModelFactory instance;
	return instance;
}

ModelType* ModelFactory::GetType(ID3D11Device* device, const std::string& filepath)
{
	// TypeObjectを取得または生成
	if (m_types.count(filepath) > 0)
	{
		return m_types[filepath].get();
	}

	auto newType = std::make_unique<ModelType>(device, filepath);
	if (newType->GetModelData())
	{
		ModelType* ptr = newType.get();
		m_types[filepath] = std::move(newType);
		return ptr;
	}

	return nullptr;
}