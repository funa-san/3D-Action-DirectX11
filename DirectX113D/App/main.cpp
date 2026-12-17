#include <Windows.h>
#include <memory>
#include "App/Application.h"

// GPUが2つあるノートPCで、内蔵GPUではなく性能の高いGPUを使うようドライバーに伝える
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
	// delete を書き忘れても解放されるよう、unique_ptr で持つ
	auto application = std::make_unique<Application>();

	// 初期化に失敗したら、ループには入らない
	const bool isInitialized = application->Init(hInstance);
	if (isInitialized)
	{
		application->Loop();
	}

	// 途中で失敗していても、作れた分だけ片付ける
	application->Terminate();

	// 何も表示されずに終わると原因が分からないので、失敗したことだけは知らせる（詳しくはコンソールのログ）
	if (!isInitialized)
	{
		MessageBoxW(nullptr, L"起動に失敗しました。コンソールのログを確認してください。", L"起動エラー", MB_OK | MB_ICONERROR);
		return 1;
	}
	return 0;
}