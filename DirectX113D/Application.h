#pragma once
#include <winsock2.h>

#include "Window.h"
#include <d3d11.h> 
#pragma comment(lib, "d3d11.lib") 

class Application
{
private:
	Window m_window;
	ID3D11Device* m_pDevice = nullptr;
	ID3D11DeviceContext* m_pDeviceContext = nullptr;
	IDXGISwapChain* m_pSwapChain = nullptr;
	ID3D11RenderTargetView* m_pRenderTargetView = nullptr;
	ID3D11DepthStencilView* m_pDepthStencilView = nullptr;
	// アプリのメインループ
	bool GameLoop();

public:
	void Init(HINSTANCE hInst);
	void Loop();
	void Terminate();
};

