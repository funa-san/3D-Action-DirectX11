/**
 * @brief ステージ編集用のImGui描画を専門に行うクラス
 * @details
 * StageManagerから開発時にしか使わないエディタUIを分離したものです。
 * 製品のロジックとエディタ機能では変更される理由が異なるため、
 * NetworkDiagnosticsと同じ考え方で切り出しています。
 * この分離により StageManager は ImGui へ一切依存しなくなります。
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <vector>

class StageManager;

class StageEditorUI
{
private:
    // ImGuiの入力欄が保持する状態
    // 元は関数内のstatic変数だったが、インスタンスごとに独立させるためメンバにしている
    char m_texturePath[256] = "Asset/Texture/siba1.jpg";
    int  m_selectedModelIndex = 0;

    /**
     * @brief 配置済みタイルの一覧と、個別の姿勢編集UIを描画する
     * @return 削除が要求されたタイルの番号（要求が無ければ -1）
     */
    int DrawTileList(StageManager& stage);

public:
    /**
     * @brief ステージ編集ウィンドウを描画する
     * @param stage 編集対象のステージ
     * @param device オブジェクト追加時のモデル生成に使用する
     * @param playerPos 新規オブジェクトを配置する基準座標
     * @param roadPoints 保存時に書き出すコースの制御点
     * @param centerPoints ゴールライン位置の指定に使うコース中心点
     */
    void DrawStageEditor(StageManager& stage, ID3D11Device* device,
        const DirectX::XMFLOAT3& playerPos,
        const std::vector<DirectX::XMFLOAT3>& roadPoints,
        const std::vector<DirectX::XMFLOAT3>& centerPoints);

    /**
     * @brief スポーン地点（1P〜4P）の編集UIを描画する
     */
    void DrawSpawnEditor(StageManager& stage);
};