#pragma once
#include <d3d11.h>

class Scene
{
public:
	virtual ~Scene() = default; //デストラクタでメモリ開放

	virtual void Init(ID3D11Device* device) = 0;        // 初期化
	virtual void Update() = 0;                          // 更新
	virtual void Draw(ID3D11DeviceContext* context) = 0; // 描画
};
