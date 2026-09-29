#include <Windows.h>
#include "Application.h"

// GPUが2つあるノートPCで、内蔵GPUではなく性能の高いGPUを使うようドライバーに伝える
// （実行ファイルがこの名前の値を公開していると、NVIDIA / AMD のドライバーが高性能側を選ぶ）
extern "C"
{
	__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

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