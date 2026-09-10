#pragma once
#include <memory>
#include "Scene.h"

class SceneManager
{
private:
	//現在のシーンのメモリを管理
	std::unique_ptr<Scene> m_pCurrentScene = nullptr;
	// 遷移先のシーンを予約しておくためのポインタ
	Scene* m_pNextScene = nullptr;
	ID3D11Device* m_pNextDevice = nullptr;
	SceneManager() = default;

public:
	static SceneManager& Instance();

	// 新しいシーンに切り替える
	void ChangeScene(Scene* pNextScene, ID3D11Device* device);

	void Update();

	void Draw(ID3D11DeviceContext* context);

	/**
	 * @brief ポストプロセス後のUI描画を現在のシーンへ委譲する
	 */
	void DrawUI(ID3D11DeviceContext* context);
};

