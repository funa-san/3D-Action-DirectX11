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
#include "Input.h"
#include "LogConsole.h"

#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

#include <iostream>
#include <imgui.h>
#include <imgui_impl_win32.h> 
#include <imgui_impl_dx11.h>
#include <dxgi.h>
#include <filesystem>
#include <string>

namespace
{
    /**
     * @brief ImGui に日本語を表示できるフォントを読み込む
     * @details Windows に入っているフォントを上から順に探し、最初に見つかったものを使う
     *          （ImGui 1.92 は使う文字をその場で作るので、日本語の文字範囲を指定しなくてよい）
     * @return 読み込めたら true
     */
    bool LoadJapaneseImGuiFont()
    {
        // 読みやすさを優先した順（UDフォント → メイリオ → 游ゴシック → MSゴシック）
        const char* FONT_FILES[] = { "BIZ-UDGothicR.ttc", "meiryo.ttc", "YuGothM.ttc", "msgothic.ttc" };
        constexpr float FONT_SIZE = 16.0f;

        // Windows が C ドライブ以外に入っていても探せるよう、場所はOSに聞く
        char windowsDir[MAX_PATH] = {};
        if (GetWindowsDirectoryA(windowsDir, MAX_PATH) == 0) return false;

        ImGuiIO& io = ImGui::GetIO();
        for (const char* fileName : FONT_FILES)
        {
            const std::string path = std::string(windowsDir) + "\\Fonts\\" + fileName;

            // 無いファイルを渡すと ImGui の中で止まるので、先に確かめる
            if (!std::filesystem::exists(path)) continue;

            if (io.Fonts->AddFontFromFileTTF(path.c_str(), FONT_SIZE) != nullptr) return true;
        }
        return false;
    }
}

bool Application::GameLoop()
{
    static constexpr float CLEAR_COLOR[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    static constexpr float LETTERBOX_COLOR[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    TimeManager::Instance().Update();
    m_postProcess.BeginFrame();

    SceneManager::Instance().Update();

    // F11でボーダーレス全画面を切り替える
    if (Input::GetKeyTrigger(VK_F11))
    {
        m_window.ToggleFullscreen();
    }

    // ウィンドウサイズの変化に追従する（全画面切り替え・手動リサイズの両方）
    UpdateBackBufferSize();

    // シーンの更新で Inspector の幅が決まったので、ゲーム画面をその左側に収める
    UpdateScreenLayout(SceneManager::Instance().GetEditorPanelWidth());

    // シーンをオフスクリーンへ描画する（常に1280x720の内部解像度）
    m_sceneRT.Begin(m_pDeviceContext.Get(), CLEAR_COLOR);

    LightingManager::Instance().Apply(m_pDeviceContext.Get());
    SceneManager::Instance().Draw(m_pDeviceContext.Get());

    m_sceneRT.Resolve(m_pDeviceContext.Get());

    // 黒帯部分を塗るため、先にバックバッファ全体をクリアする
    m_pDeviceContext->ClearRenderTargetView(m_pRenderTargetView.Get(), LETTERBOX_COLOR);

    // ポストプロセスを通し、縦横比を保った領域へ出力する
    m_postProcess.Apply(m_pDeviceContext.Get(), m_sceneRT.GetSRV(),
        m_pRenderTargetView.Get(), m_screenLayout);

    // UIはバックバッファ全体をビューポートにしてから描く
    // （SpriteBatchはビューポートから射影行列を作るため、ここを揃える必要がある）
    D3D11_VIEWPORT fullVp = {};
    fullVp.Width = static_cast<float>(m_backBufferWidth);
    fullVp.Height = static_cast<float>(m_backBufferHeight);
    fullVp.MinDepth = 0.0f;
    fullVp.MaxDepth = 1.0f;
    m_pDeviceContext->RSSetViewports(1, &fullVp);

    SceneManager::Instance().DrawUI(m_pDeviceContext.Get());

    // ImGuiは最後にバックバッファへ直接描く（解像度に応じて自動で追従する）
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    m_pSwapChain->Present(0, 0);

    return true;
}

void Application::UpdateBackBufferSize()
{
    UINT width = 0;
    UINT height = 0;
    m_window.GetClientSize(width, height);

    // 最小化中はサイズが0になるため、その間は何もしない
    if (width == 0 || height == 0) return;
    if (width == m_backBufferWidth && height == m_backBufferHeight) return;

    m_backBufferWidth = width;
    m_backBufferHeight = height;

    // ResizeBuffersの前に、バックバッファを参照しているビューを必ず解放する
    // （参照が残っているとリサイズに失敗する）
    m_pRenderTargetView.Reset();
    m_pDeviceContext->OMSetRenderTargets(0, nullptr, nullptr);

    if (FAILED(m_pSwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
    {
        std::cout << "[Render Error] Failed to resize the swap chain." << std::endl;
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11Texture2D> pBackBuffer;
    m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(pBackBuffer.GetAddressOf()));
    m_pDevice->CreateRenderTargetView(pBackBuffer.Get(), nullptr, m_pRenderTargetView.GetAddressOf());
}

void Application::UpdateScreenLayout(float reservedRightWidth)
{
    // パネルの左側に、上へ詰めて収める（ポストプロセスとUIの両方がこの配置を使う）
    m_screenLayout = ScreenLayout::CalculateBesidePanel(m_backBufferWidth, m_backBufferHeight, reservedRightWidth);
    SpriteManager::Instance().SetScreenLayout(m_screenLayout);
}

void Application::Init(HINSTANCE hInst)
{
#ifdef _DEBUG
    // std::cout のログを、ゲーム画面の下のコンソールにも出す（元のコンソールにもそのまま出る）
    LogConsole::Instance().Install();
#endif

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
    sd.SampleDesc.Count = 1;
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

    // DXGIが既定で持つAlt+Enterの排他的全画面切り替えを無効化する
    // 排他的全画面はAlt+Tabが重く、ResizeBuffersの扱いも複雑になるため、
    // 自前のボーダーレス全画面へ一本化する
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(m_pDevice.As(&dxgiDevice)))
    {
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())))
        {
            Microsoft::WRL::ComPtr<IDXGIFactory> factory;
            if (SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
            {
                factory->MakeWindowAssociation(m_window.GetWindowHandle(), DXGI_MWA_NO_ALT_ENTER);
            }
        }
    }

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

    // 日本語を表示できるフォントにする（見つからなければ ImGui 標準の英字フォントのまま）
    if (!LoadJapaneseImGuiFont())
    {
        std::cout << "[ImGui Warning] Japanese font was not found. Using the default font." << std::endl;
    }

    ImGui_ImplWin32_Init(m_window.GetWindowHandle());
    ImGui_ImplDX11_Init(m_pDevice.Get(), m_pDeviceContext.Get());

    SpriteManager::Instance().Init(m_pDevice.Get(), m_pDeviceContext.Get());

    // シーン共通の光源バッファを生成する
    LightingManager::Instance().Init(m_pDevice.Get());

    // ポストプロセス用のオフスクリーン描画先を生成する（MSAAはバックバッファと揃える）
    if (!m_sceneRT.Init(m_pDevice.Get(), 1280, 720, 4))
    {
        std::cout << "[Render Error] Failed to create the offscreen render target." << std::endl;
    }
    if (!m_postProcess.Init(m_pDevice.Get(), 1280, 720))
    {
        std::cout << "[Render Error] Failed to initialize post process." << std::endl;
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
        std::cout << "[Render Error] Failed to initialize particle system." << std::endl;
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

    // std::cout の出力先を元に戻す（この後に書かれたログも、元のコンソールへ出るように）
    LogConsole::Instance().Uninstall();
}