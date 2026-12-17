#include "Engine/Platform/Window.h"
#include "imgui.h"
#include <tchar.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

Window::Window()
	:m_sizeWindow()
{
	m_sizeWindow.cx = 1280;
	m_sizeWindow.cy = 720;
}

Window::~Window()
{

}

bool Window::Init(HINSTANCE hInst)
{
	// ウィンドウクラスの登録
	m_wc.style = CS_HREDRAW | CS_VREDRAW;
	m_wc.lpfnWndProc = (WNDPROC)Window::MainWndProc;
	m_wc.cbClsExtra = 0;
	m_wc.cbWndExtra = 0;
	m_wc.hInstance = hInst;
	m_wc.hIcon = LoadIcon(hInst, IDI_APPLICATION);
	m_wc.hCursor = LoadCursor(hInst, IDC_ARROW);
	m_wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
	m_wc.lpszMenuName = nullptr;
	m_wc.lpszClassName = _T("ShowWindow");
	if (!RegisterClass(&m_wc))
	{
		return false;
	}

	// メインウィンドウの作成
	RECT rect;
	rect.top = 0;
	rect.left = 0;
	rect.right = m_sizeWindow.cx;
	rect.bottom = m_sizeWindow.cy;
	AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

	m_hWindow = CreateWindow(m_wc.lpszClassName, _T("ShowWIndow"),
		WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT, CW_USEDEFAULT,
		rect.right - rect.left, rect.bottom - rect.top,
		nullptr, nullptr, hInst, nullptr);
	if (m_hWindow == nullptr)
	{
		return false;
	}

	// ウィンドウ表示
	ShowWindow(m_hWindow, SW_SHOWNORMAL);
	UpdateWindow(m_hWindow);

	return true;
}

bool Window::Terminate()
{
	DestroyWindow(GetWindowHandle());

	// ウインドウ クラスの登録解除
	UnregisterClass(m_wc.lpszClassName, m_wc.hInstance);
	m_hWindow = nullptr;
	return true;
}

bool Window::MessageLoop()
{
	// キューに溜まったメッセージを毎フレームすべて処理する
	// （1件ずつしか処理しないと入力の遅延がどんどん蓄積するため）
	while (PeekMessage(&m_msg, nullptr, 0, 0, PM_REMOVE))
	{
		// アプリケーションが終わるときにmessageがWM_QUITになる
		if (m_msg.message == WM_QUIT)
		{
			return false;
		}

		TranslateMessage(&m_msg);
		DispatchMessage(&m_msg);
	}
	return true;
}

LRESULT Window::MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
	{
		return true;
	}

	switch (msg)
	{
	case WM_DESTROY:
		// アプリ終了
		PostQuitMessage(0);
		return 0;
	}

	// デフォルト処理
	return DefWindowProc(hWnd, msg, wParam, lParam);
}

HWND Window::GetWindowHandle()
{
	return m_hWindow;
}

void Window::ToggleFullscreen()
{
	if (!m_hWindow) return;

	if (!m_isFullscreen)
	{
		// 復帰用に現在のスタイルと配置を控えておく
		m_windowedStyle = GetWindowLong(m_hWindow, GWL_STYLE);
		GetWindowPlacement(m_hWindow, &m_windowedPlacement);

		// ウィンドウが乗っているモニターの領域を取得する
		HMONITOR monitor = MonitorFromWindow(m_hWindow, MONITOR_DEFAULTTONEAREST);
		MONITORINFO info = { sizeof(MONITORINFO) };
		if (!GetMonitorInfo(monitor, &info)) return;

		// 枠とタイトルバーを外し、モニター全体へ広げる
		SetWindowLong(m_hWindow, GWL_STYLE, WS_POPUP | WS_VISIBLE);
		SetWindowPos(m_hWindow, HWND_TOP,
			info.rcMonitor.left, info.rcMonitor.top,
			info.rcMonitor.right - info.rcMonitor.left,
			info.rcMonitor.bottom - info.rcMonitor.top,
			SWP_FRAMECHANGED | SWP_NOOWNERZORDER);

		m_isFullscreen = true;
	}
	else
	{
		// 元のスタイルと位置へ戻す
		SetWindowLong(m_hWindow, GWL_STYLE, m_windowedStyle);
		SetWindowPlacement(m_hWindow, &m_windowedPlacement);
		SetWindowPos(m_hWindow, nullptr, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOOWNERZORDER);

		m_isFullscreen = false;
	}
}

void Window::GetClientSize(UINT& outWidth, UINT& outHeight) const
{
	outWidth = 0;
	outHeight = 0;
	if (!m_hWindow) return;

	RECT rect{};
	if (!GetClientRect(m_hWindow, &rect)) return;

	outWidth = static_cast<UINT>(rect.right - rect.left);
	outHeight = static_cast<UINT>(rect.bottom - rect.top);
}