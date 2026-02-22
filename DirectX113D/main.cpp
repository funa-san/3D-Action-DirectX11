#include <Windows.h>
#include "Application.h"
#include <imgui.h>
#include <imgui_impl_win32.h> // これを追記（ImGui_ImplWin32_Init のため）
#include <imgui_impl_dx11.h> 

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int)
{
	Application* application = new Application();

	// アプリ初期化
	application->Initialize(hInst);

	// ループ : アプリメインの実装をかく
	application->Loop();

	// アプリ終了処理
	application->Terminate();

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	delete(application);

	return 0;
}