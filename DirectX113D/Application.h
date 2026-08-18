/**
 * @file Application.h
 * @brief アプリケーションの基盤となるウィンドウ生成とDirectX11の初期化・管理
 * @details
 * メインループの制御および、DirectX11の主要なデバイスやスワップチェーンを管理します。
 * メモリリークを防ぐため、DirectXオブジェクトはすべて Microsoft::WRL::ComPtr で管理しています。
 */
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

    // DirectX11 リソース群 (ComPtrによる自動メモリ管理)
    Microsoft::WRL::ComPtr<ID3D11Device> m_pDevice;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_pDeviceContext;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_pSwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pRenderTargetView;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_pDepthStencilView;

    /**
     * @brief アプリケーションのメインループ（1フレームの処理）
     * @return bool 実行を継続する場合はtrue、終了要求があればfalse
     */
    bool GameLoop();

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
};