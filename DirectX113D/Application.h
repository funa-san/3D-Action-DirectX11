#pragma once
#include "Window.h"

class Application
{
private:
	Window m_window;
	// アプリのメインループ
	bool GameLoop();

public:
	void Initialize(HINSTANCE hInst);
	void Loop();
	void Terminate();
};

