#include "Application.h"
#include <imgui.h>
#include <imgui_impl_win32.h> 
#include <imgui_impl_dx11.h>

bool Application::GameLoop()
{
	// 静的な変数（フレームをまたいで値を保持する）
	static float color[3] = { 0.45f, 0.55f, 0.60f };
	static int counter = 0;

	// 背景クリア（ImGuiで指定した色を使う）
	m_pDeviceContext->OMSetRenderTargets(1, &m_pRenderTargetView, nullptr);
	m_pDeviceContext->ClearRenderTargetView(m_pRenderTargetView, color);

	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	ImGui::Begin("Debug Menu");

	// 背景色を変えるスライダー
	ImGui::ColorEdit3("Background Color", color);

	// クリックで増えるカウンター
	if (ImGui::Button("Click Me!")) {
		counter++;
	}
	ImGui::Text("Counter: %d", counter);

	ImGui::End();

	ImGui::Render();
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	m_pSwapChain->Present(1, 0);

	return true;
}

void Application::Initialize(HINSTANCE hInst)
{
	m_window.Initialize(hInst);

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferCount = 1;
	sd.BufferDesc.Width = 1280;
	sd.BufferDesc.Height = 720;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = m_window.GetWindowHandle();
	sd.SampleDesc.Count = 1;
	sd.SampleDesc.Quality = 0;
	sd.Windowed = TRUE;

	D3D11CreateDeviceAndSwapChain(
		nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
		D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pDevice, nullptr, &m_pDeviceContext
	);

	// レンダーターゲットビューの作成
	ID3D11Texture2D* pBackBuffer;
	m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
	m_pDevice->CreateRenderTargetView(pBackBuffer, nullptr, &m_pRenderTargetView);
	pBackBuffer->Release();

	// ImGui初期化
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui_ImplWin32_Init(m_window.GetWindowHandle());
	ImGui_ImplDX11_Init(m_pDevice, m_pDeviceContext);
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

