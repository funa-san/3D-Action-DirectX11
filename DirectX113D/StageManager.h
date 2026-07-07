#pragma once
#include <vector>
#include <memory>
#include <string>
#include <DirectXMath.h>
#include <nlohmann/json.hpp>

#include "StageObject.h"
#include "Spline.h"
#include "RoadMeshGenerator.h"
#include "Model.h"

class StageManager {
private:
    std::string m_configPath;
    std::vector<std::unique_ptr<StageObject>> m_tiles;

    // スレージマネージャ事態が道データを持つ
    Spline m_roadSpline;
    RoadMeshGenerator m_roadGenerator;
    std::unique_ptr<Model> m_dynamicRoadModel;

public:
    StageManager() = default;
    ~StageManager() = default;

    // 初期化（ファイルからロード）
    void Init(ID3D11Device* device, const std::string& path, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);
   
    // 更新（エディタUIの表示）
    void Update();
   
    // 描画（全タイルの描画）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);
   
    // 保存と読み込み
    void Save(const std::vector<DirectX::XMFLOAT3>& roadPoints = {});
    void Load(ID3D11Device* device, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);

    void DrawEditorGUI(ID3D11Device* device, DirectX::XMFLOAT3 playerPos, const std::vector<DirectX::XMFLOAT3>& roadPoints);
};