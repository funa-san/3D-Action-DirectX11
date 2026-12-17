#pragma once
#include "Game/Stage/StageObject.h"
#include "Game/Stage/Spline.h"
#include "Game/Stage/RoadMeshGenerator.h"
#include "Engine/Graphics/Model/Model.h"
#include "Game/Race/IRaceCourse.h"
#include "RaceRules.h"

#include <vector>
#include <memory>
#include <string>
#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

// スポーン地点を管理する構造体
struct SpawnPoint
{
    DirectX::XMFLOAT3 pos = { 0.0f, 1.0f, 0.0f };
    float rotY = 0.0f; // スタート時の車の向き
};

class StageManager : public IRaceCourse {
private:
    std::string m_configPath;
    std::vector<std::unique_ptr<StageObject>> m_tiles;

    // スレージマネージャ事態が道データを持つ
    Spline m_roadSpline;
    RoadMeshGenerator m_roadGenerator;
    std::unique_ptr<Model> m_dynamicRoadModel;
    std::unique_ptr<Model> m_dynamicKerbModel;

    int m_goalLineIndex = 0; // コース上のどの位置かを示す番号
    uint32_t m_courseHash = 0; // 読み込んだ道の形のハッシュ（入室の時に送り、サーバーの道の形と同じかを確かめる）
    std::unique_ptr<Model> m_goalLineModel; // ゴールラインのメッシュ

    // 定員分のスタート地点を保持する配列
    SpawnPoint m_spawnPoints[MAX_RACE_PLAYERS];

    // 画像ファイル不要の `#Plane` を流用するためのポインタ
    ModelType* m_spawnMarkerModel = nullptr;

    // 道に描いた印（ゴールライン・スポーンの印）用の深度。道より少し浮かせて描くが、深度は書かないのでタイヤを隠さない
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_roadMarkDepthState;

public:
    StageManager() = default;
    ~StageManager() = default;

    // 初期化（ファイルからロード）
    void Init(ID3D11Device* device, const std::string& path, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);
   
    // 更新（エディタUIの表示）。dt は前のフレームからの経過時間（秒）
    void Update(float dt);
   
    // 描画（全タイルの描画）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, const std::vector<DirectX::XMFLOAT3>* pEditorCenterPoints = nullptr);
   
    bool IsOnRoad(DirectX::XMFLOAT3 pos);

    // 保存と読み込み
    void Save(const std::vector<DirectX::XMFLOAT3>& roadPoints = {});
    void Load(ID3D11Device* device, std::vector<DirectX::XMFLOAT3>* outRoadPoints = nullptr, bool generateRoadMesh = true);

    // 指定したプレイヤーID（0〜3）のスタート位置と回転を取得する
    void GetStartPosition(int playerId, DirectX::XMFLOAT3& outPos, DirectX::XMFLOAT3& outRot) const;

    // ラップ判定用の関数
    int GetClosestPointIndex(DirectX::XMFLOAT3 pos, int hintIndex = -1, int searchRange = 5) const;
   
    // 車の先端座標からフロート値を取得する
    float GetRaceProgress(DirectX::XMFLOAT3 pos, int hintIndex = -1, int searchRange = 5) const;

    // 自動運転AIのために、指定したインデックスのコース中心座標を取得する
    DirectX::XMFLOAT3 GetCenterPoint(int index) const override;

    int GetGoalLineIndex() const override { return m_goalLineIndex; }

    /// @brief 読み込んだ道の形のハッシュ（制御点の x と z から CourseRoad::HashPoints で作る。サーバーの道の形と比べる）
    uint32_t GetCourseHash() const { return m_courseHash; }
    int GetTotalPointsCount() const override { return static_cast<int>(m_roadGenerator.GetCenterPoints().size()); }

    // ---- IRaceCourse（周回とゴールの判定に使う形。探す範囲はいつもの既定値） ----
    float FindProgress(const DirectX::XMFLOAT3& pos, int hintIndex) const override { return GetRaceProgress(pos, hintIndex); }
    int FindClosestPoint(const DirectX::XMFLOAT3& pos, int hintIndex) const override { return GetClosestPointIndex(pos, hintIndex); }
    bool CheckOnRoad(const DirectX::XMFLOAT3& pos) override { return IsOnRoad(pos); }

   // ステージ編集用の操作API（StageEditorUIから使用する）
   /**
    * @brief 配置オブジェクトを追加する
    */
    void AddTile(std::unique_ptr<StageObject> tile);

    /**
     * @brief 指定番号の配置オブジェクトを削除する（範囲外は無視）
     */
    void RemoveTile(int index);

    /**
     * @brief 配置オブジェクトの総数を取得する
     */
    int GetTileCount() const { return static_cast<int>(m_tiles.size()); }

    /**
     * @brief 指定番号の配置オブジェクトを取得する
     * @return 範囲外なら nullptr
     */
    StageObject* GetTile(int index);

    /**
     * @brief ゴールラインの位置（コース上のポイント番号）を設定する
     */
    void SetGoalLineIndex(int index) { m_goalLineIndex = index; }

    /**
     * @brief スポーン地点を編集するための参照を取得する（範囲外はクランプ）
     */
    SpawnPoint& GetSpawnPointRef(int index);

    // 前のフレームと今のフレームの座標を比較して、線を跨いだか判定する
    bool CheckGoalLineCrossing(DirectX::XMFLOAT3 oldPos, DirectX::XMFLOAT3 newPos) const;
};