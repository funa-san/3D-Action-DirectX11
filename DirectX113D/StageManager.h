#pragma once
#include <vector>
#include <memory>
#include <string>
#include "StageObject.h"
#include <nlohmann/json.hpp>

class StageManager {
public:
    StageManager() = default;
    ~StageManager() = default;

    // 初期化（ファイルからロード）
    void Init(ID3D11Device* device, const std::string& path);

    // 更新（エディタUIの表示）
    void Update(ID3D11Device* device, DirectX::XMFLOAT3 playerPos);

    // 描画（全タイルの描画）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    // 保存と読み込み
    void Save();
    void Load(ID3D11Device* device);

private:
    std::string m_configPath;
    std::vector<std::unique_ptr<StageObject>> m_tiles;
};