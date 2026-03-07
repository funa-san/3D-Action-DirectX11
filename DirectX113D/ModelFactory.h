#pragma once
#include <map>
#include <string>
#include <memory>
#include "ModelType.h"


class ModelFactory
{
private:
	ModelFactory() = default;
	~ModelFactory() = default;

	// コピー禁止設定
	ModelFactory(const ModelFactory&) = delete;
	ModelFactory& operator=(const ModelFactory&) = delete;

	// ファイルパスをキーにしてModelを管理
	std::map<std::string, std::unique_ptr<ModelType>> m_types;

public:
	static ModelFactory& Instance();
	ModelType* GetType(ID3D11Device* device, const std::string& filepath);
};

