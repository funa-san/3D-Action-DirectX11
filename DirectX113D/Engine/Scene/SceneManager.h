#pragma once
#include <memory>
#include "Engine/Scene/Scene.h"

/**
 * @class SceneManager
 * @brief 今のシーンを持ち、シーンの切り替えを受け持つ（シングルトン）
 * @details
 * 切り替えは予約にして、Update の最後でまとめて行う。シーンの Update の途中で次のシーンを予約しても、
 * 動いている最中のシーンが消えることはない（自分自身を消して落ちる事故が起きない）。
 *
 * シングルトンにしている理由：今のシーンはアプリに1つしか無く、シーンが次のシーンを予約する時に呼ぶため。
 * 呼んでよいのは App・Tools と、Game/Scenes のフォルダーだけ（ARCHITECTURE.md の「Singleton の仕分け」）
 */
class SceneManager
{
private:
	std::unique_ptr<Scene> m_pCurrentScene = nullptr; ///< 今のシーン（持ち主はここだけ）
	std::unique_ptr<Scene> m_pNextScene;              ///< 予約した次のシーン（Update の最後で今のシーンと入れ替える）
	ID3D11Device* m_pNextDevice = nullptr;            ///< 次のシーンの Init に渡すデバイス
	SceneServices m_services;                         ///< 各シーンへ渡す外の窓口

	SceneManager() = default;

public:
	SceneManager(const SceneManager&) = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	/// @brief ただ1つのインスタンス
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

	/**
	 * @brief 今のシーンを更新し、予約があればその後で切り替える
	 * @details 切り替えると、古いシーンのデストラクタ → 新しいシーンの Init の順に呼ばれる
	 * @param dt 前のフレームからの経過時間（秒。今のシーンの Update に渡す）
	 * @return このフレームでシーンを切り替えたら true（重い読み込みの時間を次の dt に入れないよう、呼ぶ側が時計を測り直す）
	 */
	[[nodiscard]] bool Update(float dt);

	/**
	 * @brief 今のシーンの 3D を描く（ポストプロセスの対象）
	 * @param context DirectX のデバイスコンテキスト
	 */
	void Draw(ID3D11DeviceContext* context);

	/**
	 * @brief ポストプロセスの後に、今のシーンの UI を描く
	 * @details 前後で SpriteManager の Begin と End を呼ぶので、シーンは Sprite2D::Draw を呼ぶだけでよい
	 * @param context DirectX のデバイスコンテキスト
	 */
	void DrawUI(ID3D11DeviceContext* context);

	/**
	 * @brief 今のシーンが開いている、別のウィンドウを描く（ゲームの画面を表示した後に呼ぶ）
	 * @param context DirectX のデバイスコンテキスト
	 */
	void DrawSubWindows(ID3D11DeviceContext* context);

	/**
	 * @brief 今のシーンで、エディタのパネルが画面の右側に使っている幅
	 * @return 幅（ピクセル）。シーンがなければ 0
	 */
	float GetEditorPanelWidth() const;
};