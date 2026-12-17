/**
 * @file Application.h
 * @brief アプリケーションの基盤となるウィンドウ生成とDirectX11の初期化・管理
 * @details
 * メインループの制御および、DirectX11の主要なデバイスやスワップチェーンを管理します。
 * メモリリークを防ぐため、DirectXオブジェクトはすべて Microsoft::WRL::ComPtr で管理しています。
 */
#pragma once
#include "Engine/Platform/Window.h"
#include "Engine/Graphics/RenderTexture.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Engine/Core/TimeManager.h"
#include "Game/Bot/LocalBotManager.h"
#include "Game/Bot/BotViewSet.h"
#include "App/LocalServerLauncher.h"
#include <d3d11.h> 
#include <wrl/client.h>

#pragma comment(lib, "d3d11.lib") 

class Application
{
private:
    Window m_window;

    // DirectX11 リソース群 (ComPtrによる自動メモリ管理)
    Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pDeviceContext;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_pSwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pRenderTargetView;

    // ポストプロセス用のオフスクリーン描画先と、全画面転送処理
    RenderTexture m_sceneRT;
    PostProcess m_postProcess;

    // 現在のバックバッファのサイズと、内部解像度の配置情報
    UINT m_backBufferWidth = 1280;
    UINT m_backBufferHeight = 720;
    ScreenLayout m_screenLayout;

    // フレームの経過時間を測る時計。ここで測った dt を SceneManager → シーン → 部品へ引数で渡す（どこも時計を直接読まない）
    TimeManager m_time;

    // ゲームの中で走る bot。ロビーとレースをまたいで生きるので、シーンではなくアプリが持ち、シーンへは SceneServices で渡す
    LocalBotManager m_localBots;

    // bot の視点のウィンドウ。bot を部屋に足した時から開き、ロビーとレースをまたいで開いたままにする
    BotViewSet m_botViews;

    // exe をダブルクリックした時に一緒に起動したゲームサーバー（ゲームを閉じると一緒に終わる）
    LocalServerLauncher m_localServer;

    // 終了処理で「初期化できた分だけ」を戻すための記録
    bool m_isComInitialized = false; ///< COM を初期化したか
    bool m_isTimerPeriodSet = false; ///< タイマーの精度を上げたか
    bool m_isTerminated = false;     ///< 終了処理を済ませたか（二重に呼ばれても1回だけ行う）

    // 開発用の画面を出すか（Debug ビルドはいつも。Release は exe の隣に dev_tools.txt がある時だけ）
    bool m_isDevTools = false;

    /**
     * @brief アプリケーションのメインループ（1フレームの処理）
     * @return bool 実行を継続する場合はtrue、終了要求があればfalse
     */
    bool GameLoop();

    /**
     * @brief ウィンドウサイズの変化を検知し、スワップチェーンを作り直す
     */
    void UpdateBackBufferSize();

    /**
     * @brief ゲーム画面を置く場所を決める（右側のエディタのパネルを除いた所に、縦横比を保って収める）
     * @param reservedRightWidth 右側でパネルが使っている幅（ピクセル）
     */
    void UpdateScreenLayout(float reservedRightWidth);

    /**
     * @brief デバイス・スワップチェーン・バックバッファのビューを作る
     * @details 性能の高いGPU → Windows が選ぶ既定のGPU → ソフトウェア描画（WARP）の順に試す
     * @return 作れたら true
     */
    bool CreateDeviceAndSwapChain();

public:
    /**
     * @brief ウィンドウの作成とDirectX11デバイスの初期化を行う
     * @param hInst アプリケーションのインスタンスハンドル
     * @return 起動を続けられるなら true（false なら Loop を呼ばずに Terminate する）
     */
    bool Init(HINSTANCE hInst);

    /**
     * @brief メッセージループを開始し、GameLoopを毎フレーム呼び出す
     */
    void Loop();

    /**
     * @brief アプリケーション終了時のクリーンアップ処理（初期化の途中で失敗していても、できた分だけ戻す）
     */
    void Terminate();

    /**
     * @brief ポストプロセスの設定をデバッグUIから調整するためのアクセサ
     */
    PostProcess& GetPostProcess() { return m_postProcess; }
};