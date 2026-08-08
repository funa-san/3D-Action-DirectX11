#include "Application.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "GameScene.h"
#include "SpriteManager.h"
#include <imgui.h>
#include <imgui_impl_win32.h> 
#include <imgui_impl_dx11.h>

bool Application::GameLoop()
{
	// 静的な変数
	float color[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

	//ImGuiのフレームを開始
	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	SceneManager::Instance().Update();

	// 描画準備
	m_pDeviceContext->OMSetRenderTargets(1, &m_pRenderTargetView, m_pDepthStencilView);

	// ビューポート設定
	D3D11_VIEWPORT vp;
	vp.Width = 1280.0f;
	vp.Height = 720.0f;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	vp.TopLeftX = 0;
	vp.TopLeftY = 0;
	m_pDeviceContext->RSSetViewports(1, &vp);

	// 背景と深度をクリア
	m_pDeviceContext->ClearRenderTargetView(m_pRenderTargetView, color);
	m_pDeviceContext->ClearDepthStencilView(m_pDepthStencilView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

	// 描画
	SceneManager::Instance().Draw(m_pDeviceContext);

	// レンダリング
	ImGui::Render();
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	m_pSwapChain->Present(1, 0);

	return true;
}

void Application::Init(HINSTANCE hInst)
{
	m_window.Init(hInst);

	UINT msaaQuality = 0;

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferCount = 1;
	sd.BufferDesc.Width = 1280;
	sd.BufferDesc.Height = 720;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = m_window.GetWindowHandle();
	sd.SampleDesc.Count = 4;
	sd.SampleDesc.Quality = 0;
	sd.Windowed = TRUE;

	D3D11CreateDeviceAndSwapChain(
		nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
		D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pDevice, nullptr, &m_pDeviceContext
	);

	m_pDevice->CheckMultisampleQualityLevels(
		DXGI_FORMAT_R8G8B8A8_UNORM,
		4,
		&msaaQuality
	);

	// レンダーターゲットビューの作成
	ID3D11Texture2D* pBackBuffer;
	m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
	m_pDevice->CreateRenderTargetView(pBackBuffer, nullptr, &m_pRenderTargetView);
	pBackBuffer->Release();

	// 深度バッファの作成
	D3D11_TEXTURE2D_DESC depthDesc = {};
	depthDesc.Width = 1280;
	depthDesc.Height = 720;
	depthDesc.MipLevels = 1;
	depthDesc.ArraySize = 1;
	depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthDesc.SampleDesc.Count = 4;
	depthDesc.SampleDesc.Quality = 0;
	depthDesc.Usage = D3D11_USAGE_DEFAULT;
	depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

	ID3D11Texture2D* pDepthBuffer = nullptr;
	m_pDevice->CreateTexture2D(&depthDesc, nullptr, &pDepthBuffer);
	m_pDevice->CreateDepthStencilView(pDepthBuffer, nullptr, &m_pDepthStencilView);
	pDepthBuffer->Release();

	// ビューポートの設定
	D3D11_VIEWPORT vp;
	vp.Width = 1280.0f;
	vp.Height = 720.0f;
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;
	vp.TopLeftX = 0;
	vp.TopLeftY = 0;
	m_pDeviceContext->RSSetViewports(1, &vp);

	// ImGui初期化
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui_ImplWin32_Init(m_window.GetWindowHandle());
	ImGui_ImplDX11_Init(m_pDevice, m_pDeviceContext);

	// 2D描画用のスプライトバッチを初期化
	SpriteManager::Instance().Init(m_pDevice, m_pDeviceContext);

	// 最初のシーンをメモリ確保して開始
	SceneManager::Instance().ChangeScene(new TitleScene(), m_pDevice);
}

void Application::Loop()
{
	while (true)
	{
		bool result = m_window.MessageLoop();
		if (result == false)
		{
			break;
		}

		result = GameLoop();
		if (result == false)
		{
			break;
		}
	}
}

void Application::Terminate()
{
	m_window.Terminate();
}