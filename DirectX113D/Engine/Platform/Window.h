#pragma once
#include <windows.h>

class Window
{
private:
	WNDCLASS m_wc = {};
	HWND     m_hWindow = nullptr;
	SIZE     m_sizeWindow;
	MSG      m_msg = {};

	// 全画面から戻るときに復元するための情報
	bool m_isFullscreen = false;
	WINDOWPLACEMENT m_windowedPlacement = { sizeof(WINDOWPLACEMENT) };
	LONG m_windowedStyle = 0;

public:
	Window();
	virtual ~Window();

	bool Init(HINSTANCE hInst);

	bool Terminate();

	bool MessageLoop();

	static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

	HWND GetWindowHandle();

	/**
	 * @brief ボーダーレス全画面と通常ウィンドウを切り替える
	 * @details
	 * 排他的全画面(SetFullscreenState)ではなく、枠を外して
	 * モニター全体に広げる方式です。Alt+Tabの切り替えが速く、
	 * デバッグ中に他のウィンドウを触りやすいため採用しています。
	 */
	void ToggleFullscreen();
	bool IsFullscreen() const { return m_isFullscreen; }

	/**
	 * @brief クライアント領域の現在サイズを取得する
	 */
	void GetClientSize(UINT& outWidth, UINT& outHeight) const;
};

