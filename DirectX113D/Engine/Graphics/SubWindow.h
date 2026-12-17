/**
 * @file SubWindow.h
 * @brief ゲームのウィンドウとは別に開く、描画用のウィンドウ（同じデバイスで、自分のスワップチェーンを持つ）
 * @details
 * - ゲームのウィンドウを持ち主（owner）にするので、いつもゲームの手前に出て、最小化も一緒になる
 * - クリックしても手前のウィンドウ（キー入力の行き先）は変わらない。動かした後も、そのままゲームを操作できる
 * - メッセージは Window::MessageLoop が、同じスレッドの全部のウィンドウぶんをまとめて処理する
 * - 閉じるボタンではすぐ消さず、IsCloseRequested で知らせる（消すのは持ち主。描いている途中で消えないように）
 */
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <string>

class SubWindow
{
public:
    SubWindow() = default;
    ~SubWindow();

    SubWindow(const SubWindow&) = delete;
    SubWindow& operator=(const SubWindow&) = delete;

    /**
     * @brief ウィンドウとスワップチェーンを作って表示する
     * @param device ゲームと同じデバイス
     * @param owner 持ち主のウィンドウ
     * @param width, height 中身の大きさ（ピクセル）
     * @param tileIndex 何枚目か（0〜。画面の左上から横に並べる。-1 なら場所は Windows に任せる）
     * @return 作れたら true
     */
    bool Create(ID3D11Device* device, HWND owner, UINT width, UINT height, int tileIndex = -1);

    /// @brief 閉じるボタンが押されたか（持ち主のウィンドウと一緒に消えた時も true）
    bool IsCloseRequested() const { return m_isCloseRequested || !m_hwnd; }

    /// @brief タイトルを変える（同じ文字なら何もしない）
    void SetTitle(const std::wstring& title);

    /**
     * @brief 大きさの変化に合わせてから、描画先を返す
     * @return 描けない時（最小化中など）は nullptr
     */
    ID3D11RenderTargetView* BeginFrame(ID3D11DeviceContext* context);

    /// @brief 描いた絵を表示する
    void Present();

    UINT GetWidth() const { return m_width; }
    UINT GetHeight() const { return m_height; }

private:
    static constexpr const wchar_t* CLASS_NAME = L"DriftSubWindow";

    HWND m_hwnd = nullptr;
    bool m_isCloseRequested = false;
    std::wstring m_title;

    UINT m_width = 0;
    UINT m_height = 0;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_swapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_rtv;

    bool CreateBackBufferView();

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
