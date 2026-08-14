#include <Windows.h>
#include "Application.h"

int WINAPI WinMain(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPSTR lpCmdLine,
	_In_ int nShowCmd)
{
	Application* application = new Application();

	// アプリ初期化
	application->Init(hInstance);

	// ループ : アプリメインの実装をかく
	application->Loop();

	// アプリ終了処理
	application->Terminate();

	delete(application);

	return 0;
}