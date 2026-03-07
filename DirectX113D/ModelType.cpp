#include "ModelType.h"

ModelType::ModelType(ID3D11Device* device, const std::string& filepath)
{
	m_modeldata = std::make_unique<Model>();

	if (!m_modeldata->Init(device, filepath))
	{
		m_modeldata.reset();
	}
}

Model* ModelType::GetModelData() const
{
	return m_modeldata.get();
}
