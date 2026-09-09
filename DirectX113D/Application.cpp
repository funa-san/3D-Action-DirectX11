#include "Application.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "GameScene.h"
#include "Sound.h"
#include "SpriteManager.h"
#include "TimeManager.h"
#include "LightingManager.h"

#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

#include <imgui.h>
#include <imgui_impl_win32.h> 
#include <imgui_impl_dx11.h>

bool Application::GameLoop()
{
    // 静的な変数
    static constexpr float CLEAR_COLOR[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

    // ImGuiの新しいフレームを開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    // 毎フレーム時計を進める
    TimeManager::Instance().Update();
    // ゲームロジックの更新
    SceneManager::Instance().Update();

    // 描画パイプラインのセットアップ
    ID3D11RenderTargetView* rtv = m_pRenderTargetView.Get();
    m_pDeviceContext->OMSetRenderTargets(1, &rtv, m_pDepthStencilView.Get());

    D3D11_VIEWPORT vp;
    vp.Width = 1280.0f;
    vp.Height = 720.0f;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;
    m_pDeviceContext->RSSetViewports(1, &vp);

    // バックバッファと深度バッファの初期化
    m_pDeviceContext->ClearRenderTargetView(m_pRenderTargetView.Get(), CLEAR_COLOR);
    m_pDeviceContext->ClearDepthStencilView(m_pDepthStencilView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    // シーン内の全オブジェクトを描画
    // 描画の前に光源情報をピクセルシェーダーへ供給しておく
    LightingManager::Instance().Apply(m_pDeviceContext.Get());
    SceneManager::Instance().Draw(m_pDeviceContext.Get());

    // ImGuiのレンダリング
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // 画面のフリップ
    m_pSwapChain->Present(0, 0);

    return true;
}

void Application::Init(HINSTANCE hInst)
{
    // Sleepの精度を1msまで上げる（フレームリミッターの精度確保）
    timeBeginPeriod(1);

    m_window.Init(hInst);

    UINT msaaQuality = 0;

    // スワップチェーンの基本設定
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

    // デバイスとスワップチェーンの同時作成
    D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &sd, m_pSwapChain.GetAddressOf(), m_pDevice.GetAddressOf(), nullptr, m_pDeviceContext.GetAddressOf()
    );

    m_pDevice->CheckMultisampleQualityLevels(
        DXGI_FORMAT_R8G8B8A8_UNORM,
        4,
        &msaaQuality
    );

    // レンダーターゲットビューの生成
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pBackBuffer;
    m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    m_pDevice->CreateRenderTargetView(pBackBuffer.Get(), nullptr, m_pRenderTargetView.GetAddressOf());

    // 深度バッファの生成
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

    Microsoft::WRL::ComPtr<ID3D11Texture2D> pDepthBuffer;
    m_pDevice->CreateTexture2D(&depthDesc, nullptr, pDepthBuffer.GetAddressOf());
    m_pDevice->CreateDepthStencilView(pDepthBuffer.Get(), nullptr, m_pDepthStencilView.GetAddressOf());

    D3D11_VIEWPORT vp;
    vp.Width = 1280.0f;
    vp.Height = 720.0f;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;
    m_pDeviceContext->RSSetViewports(1, &vp);

    // 各種ミドルウェア・マネージャーの初期化
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplWin32_Init(m_window.GetWindowHandle());
    ImGui_ImplDX11_Init(m_pDevice.Get(), m_pDeviceContext.Get());

    SpriteManager::Instance().Init(m_pDevice.Get(), m_pDeviceContext.Get());

    // シーン共通の光源バッファを生成する
    LightingManager::Instance().Init(m_pDevice.Get());

    // サウンドシステム初期化
    Sound::Instance().Init();

    // 初期シーンのロード開始
    SceneManager::Instance().ChangeScene(new TitleScene(), m_pDevice.Get());

    // フレームリミッターの基準時間を初期化
    TimeManager::Instance().Init();
}

void Application::Loop()
{
    while (true)
    {
        // OSからのウィンドウメッセージ処理
        bool result = m_window.MessageLoop();
        if (result == false) break;

        // アプリケーション固有のループ処理
        result = GameLoop();
        if (result == false) break;

        // 60FPSになるまで待機
        TimeManager::Instance().WaitForNextFrame();
    }
}

void Application::Terminate()
{
    // 二重解放を防ぐためのガード処理
    static bool isTerminated = false;
    if (isTerminated) return;
    isTerminated = true;

    // ImGuiのリソース解放
    if (ImGui::GetCurrentContext())
    {
        if (ImGui::GetIO().BackendRendererUserData != nullptr)
        {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
        }
        ImGui::DestroyContext();
    }
    // サウンドシステム解放
    Sound::Instance().Uninit();

    m_window.Terminate();

    // タイマー精度を元に戻す
    timeEndPeriod(1);
}