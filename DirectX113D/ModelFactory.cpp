#include "ModelFactory.h"
#include "SceneManager.h"

ModelFactory& ModelFactory::Instance()
{
	static ModelFactory instance;
	return instance;
}


Model* ModelFactory::GetCreateModel(ID3D11Device* device, const std::string& filepath)
{
	if (m_modelRegistry.count(filepath) > 0)
	{
		return m_modelRegistry[filepath].get();
	}

	auto newmodel = std::make_unique<Model>();
	if (newmodel->Init(device, filepath))
	{
		Model* ptr = newmodel.get();
		m_modelRegistry[filepath] = std::move(newmodel);
		return ptr;
	}

	return nullptr;
}
