/**
 * @file Application.h
 * @brief アプリケーションの基盤となるウィンドウ生成とDirectX11の初期化・管理
 * @details
 * メインループの制御および、DirectX11の主要なデバイスやスワップチェーンを管理します。
 * メモリリークを防ぐため、DirectXオブジェクトはすべて Microsoft::WRL::ComPtr で管理しています。
 */
#pragma once
#include "Window.h"
#include "RenderTexture.h"
#include "PostProcess.h"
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

public:
    /**
     * @brief ウィンドウの作成とDirectX11デバイスの初期化を行う
     * @param hInst アプリケーションのインスタンスハンドル
     */
    void Init(HINSTANCE hInst);

    /**
     * @brief メッセージループを開始し、GameLoopを毎フレーム呼び出す
     */
    void Loop();

    /**
     * @brief アプリケーション終了時のクリーンアップ処理
     */
    void Terminate();

    /**
     * @brief ポストプロセスの設定をデバッグUIから調整するためのアクセサ
     */
    PostProcess& GetPostProcess() { return m_postProcess; }
};