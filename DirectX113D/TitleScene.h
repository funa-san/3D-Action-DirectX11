#pragma once
#include "Scene.h"
class TitleScene : public Scene
{
public:
	void Init(ID3D11Device* device) override;
	void Update() override;
	void Draw(ID3D11DeviceContext* context) override;
};

