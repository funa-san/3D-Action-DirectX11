#pragma once
#include <memory>
#include "Engine/Scene/Scene.h"

class SceneManager
{
private:
	//現在のシーンのメモリを管理
	std::unique_ptr<Scene> m_pCurrentScene = nullptr;

	// 遷移先のシーンを予約しておくためのポインタ
	std::unique_ptr<Scene> m_pNextScene;

	ID3D11Device* m_pNextDevice = nullptr;
	SceneServices m_services; ///< 各シーンへ渡す外の窓口
	SceneManager() = default;

public:
	static SceneManager& Instance();

	/**
	 * @brief シーンへ渡す外の窓口を登録する（Application の初期化で、最初のシーンより前に1回呼ぶ）
	 * @param services 窓口（中身は Application が決める）
	 */
	void SetServices(const SceneServices& services) { m_services = services; }

	/**
	 * @brief 次のフレームで切り替えるシーンを予約する（外の窓口はここで渡す）
	 * @param pNextScene 次のシーン（所有権が移動する）
	 * @param device シーンの初期化に使うD3D11デバイス
	 */
	void ChangeScene(std::unique_ptr<Scene> pNextScene, ID3D11Device* device);

	void Update();

	void Draw(ID3D11DeviceContext* context);

	/**
	 * @brief ポストプロセス後のUI描画を現在のシーンへ委譲する
	 */
	void DrawUI(ID3D11DeviceContext* context);

	/**
	 * @brief 今のシーンで、エディタのパネルが画面の右側に使っている幅
	 * @return 幅（ピクセル）。シーンがなければ 0
	 */
	float GetEditorPanelWidth() const;
};