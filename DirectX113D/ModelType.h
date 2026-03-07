#pragma once
#include "Model.h"
#include <string>
#include <memory>

class ModelType
{
private:
	std::unique_ptr<Model> m_modeldata; // 共有されるバッファデータ

public:
	ModelType(ID3D11Device* device, const std::string& filepath);

	Model* GetModelData() const;
};

