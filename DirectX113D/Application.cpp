#include "Application.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "GameScene.h"
#include "Sound.h"
#include "SpriteManager.h"
#include "TimeManager.h"
#include "LightingManager.h"
#include "GraphicsConfig.h"
#include "ParticleSystem.h"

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

    // 毎フレーム時計を進める（全シーン共通）
    TimeManager::Instance().Update();

    // 前のシーンが設定した演出量が残らないよう、毎フレーム先頭でリセットする
    m_postProcess.BeginFrame();

    // ゲームロジックの更新
    SceneManager::Instance().Update();

    // シーンをオフスクリーンへ描画する
    m_sceneRT.Begin(m_pDeviceContext.Get(), CLEAR_COLOR);

    // 描画の前に光源情報をピクセルシェーダーへ供給しておく
    LightingManager::Instance().Apply(m_pDeviceContext.Get());
    SceneManager::Instance().Draw(m_pDeviceContext.Get());

    // ポストプロセスを通してバックバッファへ出力する
    ID3D11RenderTargetView* rtv = m_pRenderTargetView.Get();

    // 全画面描画に深度は不要なので、深度バッファは外す
    m_pDeviceContext->OMSetRenderTargets(1, &rtv, nullptr);

    D3D11_VIEWPORT vp = {};
    vp.Width = 1280.0f;
    vp.Height = 720.0f;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;
    m_pDeviceContext->RSSetViewports(1, &vp);

    // MSAAを解決し、シェーダーから読める状態にする
    m_sceneRT.Resolve(m_pDeviceContext.Get());

    // ポストプロセスを通してバックバッファへ出力する
    m_postProcess.Apply(m_pDeviceContext.Get(), m_sceneRT.GetSRV(),
        m_pRenderTargetView.Get(), 1280, 720);

    // UIはポストプロセスの影響を受けないよう、バックバッファへ直接描く
    SceneManager::Instance().DrawUI(m_pDeviceContext.Get());

    // ImGuiは最後にバックバッファへ直接描く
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

    // ポストプロセス用のオフスクリーン描画先を生成する（MSAAはバックバッファと揃える）
    if (!m_sceneRT.Init(m_pDevice.Get(), 1280, 720, 4))
    {
        OutputDebugStringA("[Render] Failed to create the offscreen render target.\n");
    }
    if (!m_postProcess.Init(m_pDevice.Get(), 1280, 720))
    {
        OutputDebugStringA("[Render] Failed to initialize post process.\n");
    }

    // サウンドシステム初期化
    Sound::Instance().Init();

    // 初期シーンのロード開始
    SceneManager::Instance().ChangeScene(std::make_unique<TitleScene>(), m_pDevice.Get());

    // フレームリミッターの基準時間を初期化
    TimeManager::Instance().Init();

    // シーン側のデバッグUIから調整できるようにする
    PostProcessAccess::Register(&m_postProcess);

    // 見た目の設定をJSONから読み込む
    GraphicsConfig::Load("Asset/Config/graphics.json");

    // パーティクル基盤の初期化
    if (!ParticleSystem::Instance().Init(m_pDevice.Get()))
    {
        OutputDebugStringA("[Render] Failed to initialize particle system.\n");
    }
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