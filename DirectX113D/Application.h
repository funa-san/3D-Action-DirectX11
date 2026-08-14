#pragma once
#include <winsock2.h>

#include "Window.h"
#include <d3d11.h> 
#include <wrl/client.h>

#pragma comment(lib, "d3d11.lib") 

class Application
{
private:
	Window m_window;
	Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pDeviceContext;
	Microsoft::WRL::ComPtr<IDXGISwapChain> m_pSwapChain;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pRenderTargetView;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_pDepthStencilView;
	// アプリのメインループ
	bool GameLoop();

public:
	void Init(HINSTANCE hInst);
	void Loop();
	void Terminate();
};

