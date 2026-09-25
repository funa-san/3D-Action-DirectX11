#pragma once
#include <d3d11.h>

class Scene
{
public:
	virtual ~Scene() = default; //デストラクタでメモリ開放

	virtual void Init(ID3D11Device* device) = 0;        // 初期化
	virtual void Update() = 0;                          // 更新

	/**
	 * @brief 3Dの描画（ポストプロセスの対象になる）
	 * @details ブルームや色収差を掛けたいものはここで描画します。
	 */
	virtual void Draw(ID3D11DeviceContext* context) = 0;

	/**
	 * @brief 2D UIの描画（ポストプロセスの後、バックバッファへ直接描く）
	 * @details
	 * ブラーや色収差が掛かると文字が読めなくなるため、UIはこちらに分離します。
	 * 実装しないシーンのために純粋仮想にはしていません。
	 */
	virtual void DrawUI(ID3D11DeviceContext* context) {}

	/**
	 * @brief 画面の右側にエディタのパネル（Inspector など）が使っている幅
	 * @details ゲーム画面はこの幅を除いた左側に、縦横比を保って収める。パネルのないシーンは 0
	 * @return 幅（ピクセル）
	 */
	virtual float GetEditorPanelWidth() const { return 0.0f; }
};