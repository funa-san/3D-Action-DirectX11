#pragma once
#include <map>
#include <string>
#include <memory>
#include "Model.h"


class ModelFactory
{
private:
	ModelFactory() = default;
	~ModelFactory() = default;

	// コピー禁止設定
	ModelFactory(const ModelFactory&) = delete;
	ModelFactory& operator=(const ModelFactory&) = delete;

	// ファイルパスをキーにしてModelを管理
	std::map<std::string, std::unique_ptr<Model>> m_modelRegistry;

public:
	static ModelFactory& Instance();
	Model* GetCreateModel(ID3D11Device* device, const std::string& filepath);
};

