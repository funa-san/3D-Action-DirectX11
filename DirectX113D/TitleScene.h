#pragma once
#include "Scene.h"
class TitleScene : public Scene
{
private:
	// デバイスを記憶しておくための変数
	ID3D11Device* m_pDevice = nullptr;
public:
	void Init(ID3D11Device* device) override;
	void Update() override;
	void Draw(ID3D11DeviceContext* context) override;
};

