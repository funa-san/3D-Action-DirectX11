#include "App/Application.h"
#include "Engine/Scene/SceneManager.h"
#include "Game/Bot/LocalBotManager.h"
#include "Network/Session/MultiplayerManager.h"
#include "Engine/Core/IClock.h"
#include "Game/Scenes/TitleScene.h"
#include "Game/Scenes/GameScene.h"
#include "Engine/Audio/Sound.h"
#include "Engine/Graphics/Sprite/SpriteManager.h"
#include "Engine/Resource/TextureLibrary.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/GraphicsConfig.h"
#include "Engine/Graphics/Effect/ParticleSystem.h"
#include "Engine/Graphics/Effect/GlowRenderer.h"
#include "Engine/Graphics/Effect/TireMarkRenderer.h"
#include "Engine/Input/Input.h"
#include "Engine/Debug/LogConsole.h"
#include "Tools/DebugUIManager.h"
#include "Tools/TitleDevPanel.h"
#include "Tools/LobbyDevPanel.h"
#include "Tools/ReplayDevPanel.h"
#include "Engine/Utility/StringUtility.h"
#include "Network/Session/NetworkConfig.h"
#include "Domain/Car/CarPhysics.h"

#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

#include <dxgi1_6.h>
#pragma comment(lib, "dxgi.lib")

#include <iostream>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <filesystem>
#include <string>

namespace
{
    /**
     * @brief 開発用の画面を出すかを決める
     * @details
     * Debug ビルドはいつも出す。Release ビルドは、exe の隣に dev_tools.txt がある時だけ出す。
     * Debug ビルドはデバッグ用の C++ ランタイムを使い、Visual Studio の無い PC では起動できない（配ることもできない）。
     * なので他の PC で開発用の画面を見せる時は、同じ Release の exe に dev_tools.txt を添えて渡す
     */
    bool IsDevToolsRequested()
    {
#if defined(_DEBUG)
        return true;
#else
        wchar_t exePath[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return false;

        std::error_code ec;
        return std::filesystem::exists(std::filesystem::path(exePath).parent_path() / L"dev_tools.txt", ec);
#endif
    }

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

    /**
     * @brief 性能の高いGPUを Windows に聞いて選ぶ
     * @details main.cpp の NvOptimusEnablement は、ドライバーが読んでくれないと効かない。
     *          こちらは Windows の機能なので、GPUが2つあるノートPCでも確実に高性能な方を選べる
     * @return 見つからなければ nullptr（その時は Windows が選ぶ既定のGPUを使う）
     */
    Microsoft::WRL::ComPtr<IDXGIAdapter1> FindHighPerformanceAdapter()
    {
        // IDXGIFactory6 は Windows 10 (1803) より前には無い。作れなければ既定のGPUに任せる
        Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) return nullptr;

        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0;
            SUCCEEDED(factory->EnumAdapterByGpuPreference(
                i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(adapter.ReleaseAndGetAddressOf())));
            ++i)
        {
            DXGI_ADAPTER_DESC1 desc = {};
            if (FAILED(adapter->GetDesc1(&desc))) continue;

            // CPUで描くソフトウェアのアダプター（Microsoft Basic Render Driver）は飛ばす
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

            return adapter;
        }
        return nullptr;
    }
}

bool Application::GameLoop()
{
    static constexpr float CLEAR_COLOR[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    static constexpr float LETTERBOX_COLOR[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    m_time.Update();
    m_postProcess.BeginFrame();

    // 経過時間は、ここから SceneManager → シーン → 部品へ引数で渡す（どこも時計を直接読まない）
    if (SceneManager::Instance().Update(m_time.GetDeltaTime()))
    {
        // 新しいシーンの重い読み込みにかかった時間を、次のフレームの dt に入れない
        m_time.Init();
    }

    // ゲームの中の bot は、ロビーとレースをまたいで走るので、シーンの外で毎フレーム進める
    m_localBots.Update();

    // bot の視点のウィンドウ：部屋に足された bot の分を開き、外された bot の分を閉じる。F7 で全部閉じる・開く（どの画面でも）
    if (Input::Instance().GetKeyTrigger(VK_F7)) m_botViews.Toggle(m_localBots);
    m_botViews.Sync(m_localBots);

    // F11でボーダーレス全画面を切り替える
    if (Input::Instance().GetKeyTrigger(VK_F11))
    {
        m_window.ToggleFullscreen();
    }

    // F5 で BGM のオンオフ（どの画面でも。シーンが変わっても続く。効果音の聞き比べや録画のため）
    if (Input::Instance().GetKeyTrigger(VK_F5))
    {
        Sound::Instance().SetBgmEnabled(!Sound::Instance().IsBgmEnabled());
    }

    // ウィンドウサイズの変化に追従する（全画面切り替え・手動リサイズの両方）
    UpdateBackBufferSize();

    // シーンの更新で Inspector の幅が決まったので、ゲーム画面をその左側に収める
    UpdateScreenLayout(SceneManager::Instance().GetEditorPanelWidth());

    // シーンをオフスクリーンへ描画する（常に1280x720の内部解像度）
    m_sceneRT.Begin(m_pDeviceContext.Get(), CLEAR_COLOR);

    // 前のフレームの2D描画（SpriteBatch）が残した設定を既定に戻す
    m_pDeviceContext->OMSetDepthStencilState(nullptr, 0);
    m_pDeviceContext->RSSetState(nullptr);
    m_pDeviceContext->OMSetBlendState(nullptr, nullptr, 0xffffffff);

    LightingManager::Instance().Apply(m_pDeviceContext.Get());
    SceneManager::Instance().Draw(m_pDeviceContext.Get());

    m_sceneRT.Resolve(m_pDeviceContext.Get());

    // 黒帯部分を塗るため、先にバックバッファ全体をクリアする
    m_pDeviceContext->ClearRenderTargetView(m_pRenderTargetView.Get(), LETTERBOX_COLOR);

    // ポストプロセスを通し、縦横比を保った領域へ出力する
    m_postProcess.Apply(m_pDeviceContext.Get(), m_sceneRT.GetSRV(),
        m_pRenderTargetView.Get(), m_screenLayout);

    // UIはバックバッファ全体をビューポートにしてから描く
    D3D11_VIEWPORT fullVp = {};
    fullVp.Width = static_cast<float>(m_backBufferWidth);
    fullVp.Height = static_cast<float>(m_backBufferHeight);
    fullVp.MinDepth = 0.0f;
    fullVp.MaxDepth = 1.0f;
    m_pDeviceContext->RSSetViewports(1, &fullVp);

    SceneManager::Instance().DrawUI(m_pDeviceContext.Get());

    // ImGuiは最後にバックバッファへ直接描く
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    m_pSwapChain->Present(0, 0);

    // 別のウィンドウ（bot の視点など）は、ゲームの画面を出し終えてから描く
    SceneManager::Instance().DrawSubWindows(m_pDeviceContext.Get());

    // レースの画面が描かなかった bot の視点のウィンドウ（ロビーなど）は、待っている表示で出す
    m_botViews.RenderWaiting(m_pDeviceContext.Get(), m_localBots, m_time.GetDeltaTime());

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

bool Application::CreateDeviceAndSwapChain()
{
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

    // シェーダーは Shader Model 5.0 で書いているので、DirectX 11.0 の機能が使えるGPUだけを使う
    const D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };

    // 上から順に試す：性能の高いGPU → Windows が選ぶ既定のGPU → CPUで描くソフトウェア描画（WARP）
    // （GPUを渡す時は、ドライバーの種類を UNKNOWN にする決まり）
    struct Candidate
    {
        IDXGIAdapter* adapter;
        D3D_DRIVER_TYPE driverType;
    };
    const Microsoft::WRL::ComPtr<IDXGIAdapter1> highPerformanceAdapter = FindHighPerformanceAdapter();
    const Candidate candidates[] =
    {
        { highPerformanceAdapter.Get(), D3D_DRIVER_TYPE_UNKNOWN },
        { nullptr,                      D3D_DRIVER_TYPE_HARDWARE },
        { nullptr,                      D3D_DRIVER_TYPE_WARP },
    };

    HRESULT hr = E_FAIL;
    for (const Candidate& candidate : candidates)
    {
        // 性能の高いGPUが見つからなかった時は、その候補を飛ばす
        if (candidate.driverType == D3D_DRIVER_TYPE_UNKNOWN && candidate.adapter == nullptr) continue;

        hr = D3D11CreateDeviceAndSwapChain(
            candidate.adapter, candidate.driverType, nullptr, 0,
            featureLevels, ARRAYSIZE(featureLevels), D3D11_SDK_VERSION,
            &sd, m_pSwapChain.ReleaseAndGetAddressOf(), m_pDevice.ReleaseAndGetAddressOf(),
            nullptr, m_pDeviceContext.ReleaseAndGetAddressOf());
        if (SUCCEEDED(hr))
        {
            if (candidate.driverType == D3D_DRIVER_TYPE_WARP)
            {
                std::cout << "[Render Warning] No usable GPU was found. Using the software renderer (WARP). It will be slow." << std::endl;
            }
            break;
        }
    }

    if (FAILED(hr))
    {
        std::cout << "[Fatal Error] Failed to create the Direct3D 11 device. Error: 0x"
            << std::hex << static_cast<unsigned long>(hr) << std::dec << std::endl;
        return false;
    }

    // 実際に使っているGPUの名前をログに出す（内蔵GPUで動いていないかをすぐ確かめられるように）
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    if (SUCCEEDED(m_pDevice.As(&dxgiDevice)) && SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())))
    {
        DXGI_ADAPTER_DESC desc = {};
        if (SUCCEEDED(adapter->GetDesc(&desc)))
        {
            std::cout << "[Render] GPU: " << StringUtility::ToUtf8(desc.Description) << std::endl;
        }

        // DXGIが既定で持つAlt+Enterの排他的全画面切り替えを無効化する
        // 排他的全画面はAlt+Tabが重く、ResizeBuffersの扱いも複雑になるため、
        // 自前のボーダーレス全画面へ一本化する
        Microsoft::WRL::ComPtr<IDXGIFactory> factory;
        if (SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
        {
            factory->MakeWindowAssociation(m_window.GetWindowHandle(), DXGI_MWA_NO_ALT_ENTER);
        }
    }

    // レンダーターゲットビューの生成
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pBackBuffer;
    if (FAILED(m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(pBackBuffer.GetAddressOf())))
        || FAILED(m_pDevice->CreateRenderTargetView(pBackBuffer.Get(), nullptr, m_pRenderTargetView.GetAddressOf())))
    {
        std::cout << "[Fatal Error] Failed to create the back buffer view." << std::endl;
        return false;
    }
    return true;
}

bool Application::Init(HINSTANCE hInst)
{
    m_isDevTools = IsDevToolsRequested();

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    // std::cout のログを、ゲーム画面の下のコンソールにも出す（元のコンソールにもそのまま出る）
    if (m_isDevTools) LogConsole::Instance().Install();
#endif

    // COM はテクスチャの読み込み(WIC)と音(XAudio2)の両方が使うので、アプリが最初に1回だけ初期化する
    // （以前は Sound の中で初期化していたため、音の初期化に失敗するとテクスチャまで読めなくなっていた）
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
    {
        std::cout << "[Fatal Error] Failed to initialize COM." << std::endl;
        return false;
    }
    m_isComInitialized = true;

    // Sleepの精度を1msまで上げる（フレームリミッターの精度確保）
    timeBeginPeriod(1);
    m_isTimerPeriodSet = true;

    if (!m_window.Init(hInst))
    {
        std::cout << "[Fatal Error] Failed to create the window." << std::endl;
        return false;
    }

    // デバイスが無いと何も描けないので、作れなければ起動をやめる
    if (!CreateDeviceAndSwapChain()) return false;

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

    // ポストプロセス用のオフスクリーン描画先を生成する（4倍のMSAAで描き、Resolve で1枚にまとめてから使う）
    if (!m_sceneRT.Init(m_pDevice.Get(), 1280, 720, 4))
    {
        std::cout << "[Render Error] Failed to create the offscreen render target." << std::endl;
    }
    if (!m_postProcess.Init(m_pDevice.Get(), 1280, 720))
    {
        std::cout << "[Render Error] Failed to initialize post process." << std::endl;
    }

    // サウンドシステム初期化（失敗しても音が出ないだけで、ゲームは続ける）
    Sound::Instance().Init();

    // この PC のサーバーにつなぐ設定なら、同じフォルダーのゲームサーバーも起動する（exe をダブルクリックするだけで遊べるように）
    // 車の性能のハッシュも渡し、同じ性能の人だけが入れるようにする。開発ビルドではサーバーのログを見られるよう、最小化したコンソールを出す
    {
        const NetworkConfig netConfig = NetworkConfig::LoadOrDefault("Asset/Config/network.json");
        CarPhysicsParams carParams;
        CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);
        const bool showServerWindow = m_isDevTools;
        m_localServer.StartIfNeeded(netConfig.serverIp, netConfig.serverPort, CarPhysics::HashParams(carParams), showServerWindow);
    }

    // シーンが使う窓口を組み立てる（どの具体的なクラスを使うかを決めるのは、ここだけ）
    // 通信は MultiplayerManager 1つが、レース用とロビー用の両方の窓口になる。音は Sound、入力は Input
    MultiplayerManager& network = MultiplayerManager::Instance();
    SceneServices services;
    services.raceNetwork = &network;
    services.lobbyNetwork = &network;
    services.connectionStatus = &network;
    services.networkDiagnostics = &network.GetDiagnostics();
    services.networkDevTools = &network;
    services.sound = &Sound::Instance();
    services.input = &Input::Instance();
    static const SystemClock systemClock; // 本物の時計（アプリの間ずっと使う）
    services.clock = &systemClock;
    services.localBots = &m_localBots;
    services.botViews = &m_botViews;
    m_botViews.Init(m_pDevice.Get(), m_window.GetWindowHandle(), Sound::Instance());
    SceneManager::Instance().SetServices(services);

    // シーンの外で走る bot にも、ロビーの窓口を渡す
    m_localBots.SetLobbyNetwork(&network);

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    // レース中の開発用画面の中身（開発ツールの層）を、ゲームの層に登録する。
    // 開発ツールを入れないビルドと、dev_tools.txt の無い Release では登録しないので、ゲームの層は開発用の画面を出さない
    if (m_isDevTools)
    {
        // フレームレートの上限は、開発ツールの層が Application の TimeManager を直接触る（ゲームの層は知らなくてよい）
        RaceDebugOverlay::SetFactory([this](const RaceDebugTargets& targets) -> std::unique_ptr<IRaceDebugOverlay>
        {
            return std::make_unique<DebugUIManager>(targets, m_time);
        });

        // タイトル・ロビー・リプレイも同じ形（ゲームの層は窓口と、渡すものの型だけを知る）
        TitleDebugOverlay::Set([](const TitleDebugTargets& targets) -> std::unique_ptr<IDevOverlay>
        {
            return std::make_unique<TitleDevPanel>(targets);
        });
        LobbyDebugOverlay::Set([](const LobbyDebugTargets& targets) -> std::unique_ptr<IDevOverlay>
        {
            return std::make_unique<LobbyDevPanel>(targets);
        });
        ReplayDebugOverlay::Set([](const ReplayDebugTargets& targets) -> std::unique_ptr<IDevOverlay>
        {
            return std::make_unique<ReplayDevPanel>(targets);
        });
    }
#endif

    // 初期シーンのロード開始
    SceneManager::Instance().ChangeScene(std::make_unique<TitleScene>(), m_pDevice.Get());

    // フレームリミッターの基準時間を初期化
    m_time.Init();

    // シーン側のデバッグUIから調整できるようにする
    PostProcessAccess::Register(&m_postProcess);

    // 見た目の設定をJSONから読み込む
    GraphicsConfig::Load("Asset/Config/graphics.json");

    // パーティクル基盤の初期化
    if (!ParticleSystem::Instance().Init(m_pDevice.Get()))
    {
        std::cout << "[Render Error] Failed to initialize particle system." << std::endl;
    }

    // タイヤ痕の初期化（失敗しても、痕が出ないだけでゲームは続けられる）
    if (!TireMarkRenderer::Instance().Init(m_pDevice.Get()))
    {
        std::cout << "[Render Error] Failed to initialize tire marks." << std::endl;
    }

    // ランプの光の初期化（失敗しても、光らないだけでゲームは続けられる）
    if (!GlowRenderer::Instance().Init(m_pDevice.Get()))
    {
        std::cout << "[Render Error] Failed to initialize glow." << std::endl;
    }

    return true;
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
        m_time.WaitForNextFrame();
    }
}

void Application::Terminate()
{
    // 二重に呼ばれても1回だけ行う
    if (m_isTerminated) return;
    m_isTerminated = true;

    // ImGuiのリソース解放（初期化の途中で失敗した時は、作れた所まで）
    if (ImGui::GetCurrentContext())
    {
        if (ImGui::GetIO().BackendRendererUserData != nullptr)
        {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
        }
        ImGui::DestroyContext();
    }

    // bot の視点のウィンドウを閉じる（ゲームのウィンドウとデバイスより先に）
    m_botViews.CloseAll();

    // 使い回していたテクスチャを手放す（デバイスより先に。まだ使っている物があれば、それが手放した時に消える）
    TextureLibrary::Instance().Clear();

    // サウンドシステム解放（初期化に失敗していても安全に呼べる）
    Sound::Instance().Uninit();

    // 一緒に起動したゲームサーバーを終わらせる（起動していなければ何もしない。落ちた時はジョブが閉じて同じように終わる）
    m_localServer.Stop();

    m_window.Terminate();

    // タイマー精度を元に戻す
    if (m_isTimerPeriodSet)
    {
        timeEndPeriod(1);
        m_isTimerPeriodSet = false;
    }

    // COM は音の片付けが済んでから戻す
    if (m_isComInitialized)
    {
        CoUninitialize();
        m_isComInitialized = false;
    }

    // std::cout の出力先を元に戻す（この後に書かれたログも、元のコンソールへ出るように）
    LogConsole::Instance().Uninstall();
}