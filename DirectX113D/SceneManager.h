#pragma once
#include <memory>
#include "Scene.h"

class SceneManager
{
private:
	//現在のシーンのメモリを管理
	std::unique_ptr<Scene> m_pCurrentScene = nullptr;

	// 遷移先のシーンを予約しておくためのポインタ
	std::unique_ptr<Scene> m_pNextScene;

	ID3D11Device* m_pNextDevice = nullptr;
	SceneManager() = default;

public:
	static SceneManager& Instance();

	/**
	 * @brief 次のフレームで切り替えるシーンを予約する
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