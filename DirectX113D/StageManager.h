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
    std::unique_ptr<Model> m_dynamicKerbModel;

    int m_goalLineIndex = 0; // コース上のどの位置かを示す番号
    std::unique_ptr<Model> m_goalLineModel; // ゴールラインのメッシュ

public:
    StageManager() = default;
    ~StageManager() = default;

    // 初期化（ファイルからロード）
    void Init(ID3D11Device* device, const std::string& path, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);
   
    // 更新（エディタUIの表示）
    void Update();
   
    // 描画（全タイルの描画）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, const std::vector<DirectX::XMFLOAT3>* pEditorCenterPoints = nullptr);
   
    bool IsOnRoad(DirectX::XMFLOAT3 pos);

    // 保存と読み込み
    void Save(const std::vector<DirectX::XMFLOAT3>& roadPoints = {});
    void Load(ID3D11Device* device, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);

    void DrawEditorGUI(ID3D11Device* device, DirectX::XMFLOAT3 playerPos, const std::vector<DirectX::XMFLOAT3>& roadPoints, const std::vector<DirectX::XMFLOAT3>& centerPoints);

    // ラップ判定用の関数
    int GetClosestPointIndex(DirectX::XMFLOAT3 pos) const;
    int GetGoalLineIndex() const { return m_goalLineIndex; }
    int GetTotalPointsCount() const { return static_cast<int>(m_roadGenerator.GetCenterPoints().size()); }

    // ゴールラインの手前のスタート位置を計算して返す関数
    void GetStartPosition(DirectX::XMFLOAT3& outPos, DirectX::XMFLOAT3& outRot) const;

    // 前のフレームと今のフレームの座標を比較して、線を跨いだか判定する
    bool CheckGoalLineCrossing(DirectX::XMFLOAT3 oldPos, DirectX::XMFLOAT3 newPos) const;
};