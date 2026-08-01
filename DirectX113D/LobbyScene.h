#pragma once
#include "Scene.h"

class LobbyScene : public Scene
{
private:
    bool m_isReady = false; // 自分自身の準備が完了したか

    // デバイスを記憶しておくための変数
    ID3D11Device* m_pDevice = nullptr;

public:
    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;
};