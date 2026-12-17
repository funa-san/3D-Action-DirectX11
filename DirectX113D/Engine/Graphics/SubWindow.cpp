#include "Engine/Graphics/SubWindow.h"

#include <algorithm>
#include <iostream>

using Microsoft::WRL::ComPtr;

SubWindow::~SubWindow()
{
    if (m_hwnd) DestroyWindow(m_hwnd); // WM_NCDESTROY で m_hwnd が空になる
}

bool SubWindow::Create(ID3D11Device* device, HWND owner, UINT width, UINT height, int tileIndex)
{
    if (!device || m_hwnd) return false;
    m_device = device;

    // 2回目からは登録済みで失敗するが、そのまま使える
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = &SubWindow::WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    constexpr DWORD STYLE = WS_OVERLAPPEDWINDOW;
    constexpr DWORD EX_STYLE = WS_EX_NOACTIVATE;
    RECT rect = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
    AdjustWindowRectEx(&rect, STYLE, FALSE, EX_STYLE);
    const int outerWidth = rect.right - rect.left;
    const int outerHeight = rect.bottom - rect.top;

    // 並べる番号があれば、持ち主のいる画面の左上から、横に並べて（入らなければ次の段へ）置く
    int x = CW_USEDEFAULT;
    int y = CW_USEDEFAULT;
    MONITORINFO monitor = { sizeof(MONITORINFO) };
    if (tileIndex >= 0 && GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY), &monitor))
    {
        const RECT& work = monitor.rcWork;
        const int columns = (std::max)(1, static_cast<int>(work.right - work.left) / outerWidth);
        x = work.left + (tileIndex % columns) * outerWidth;
        y = work.top + (tileIndex / columns) * outerHeight;
    }

    if (!CreateWindowExW(EX_STYLE, CLASS_NAME, L"", STYLE, x, y,
        outerWidth, outerHeight, owner, nullptr, instance, this))
    {
        std::cout << "[SubWindow Error] Failed to create the window." << std::endl;
        return false;
    }

    // スワップチェーンは、デバイスを作ったのと同じファクトリーから作る決まり
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    if (FAILED(m_device.As(&dxgiDevice))
        || FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))
        || FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return false;

    m_width = width;
    m_height = height;
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferCount = 1;
    desc.BufferDesc.Width = width;
    desc.BufferDesc.Height = height;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; // ゲームの画面と同じ
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = m_hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    if (FAILED(factory->CreateSwapChain(m_device.Get(), &desc, m_swapChain.GetAddressOf())) || !CreateBackBufferView())
    {
        std::cout << "[SubWindow Error] Failed to create the swap chain." << std::endl;
        return false;
    }
    factory->MakeWindowAssociation(m_hwnd, DXGI_MWA_NO_ALT_ENTER);

    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    return true;
}

bool SubWindow::CreateBackBufferView()
{
    ComPtr<ID3D11Texture2D> backBuffer;
    return SUCCEEDED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())))
        && SUCCEEDED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_rtv.ReleaseAndGetAddressOf()));
}

void SubWindow::SetTitle(const std::wstring& title)
{
    if (!m_hwnd || title == m_title) return;
    m_title = title;
    SetWindowTextW(m_hwnd, title.c_str());
}

ID3D11RenderTargetView* SubWindow::BeginFrame(ID3D11DeviceContext* context)
{
    if (!context || !m_hwnd || !m_swapChain) return nullptr;

    RECT rect = {};
    if (!GetClientRect(m_hwnd, &rect)) return nullptr;
    const UINT width = static_cast<UINT>(rect.right - rect.left);
    const UINT height = static_cast<UINT>(rect.bottom - rect.top);
    if (width == 0 || height == 0) return nullptr;

    if (width != m_width || height != m_height || !m_rtv)
    {
        // バックバッファを参照しているものを全部手放してから、大きさを変える
        context->OMSetRenderTargets(0, nullptr, nullptr);
        m_rtv.Reset();
        if (FAILED(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)) || !CreateBackBufferView()) return nullptr;
        m_width = width;
        m_height = height;
    }
    return m_rtv.Get();
}

void SubWindow::Present()
{
    if (m_swapChain) m_swapChain->Present(0, 0);
}

LRESULT CALLBACK SubWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE)
    {
        auto* created = static_cast<SubWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        created->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    auto* self = reinterpret_cast<SubWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_CLOSE:
        if (self) self->m_isCloseRequested = true;
        return 0;

    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_ERASEBKGND:
        return 1; // 毎フレーム全体を描くので、背景は塗らない（ちらつき防止）

    case WM_NCDESTROY:
        // 持ち主のウィンドウが先に消えると、このウィンドウも Windows が消す
        if (self) self->m_hwnd = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
