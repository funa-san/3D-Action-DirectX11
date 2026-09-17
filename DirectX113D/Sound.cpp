#include "Sound.h"

#ifdef _XBOX //Big-Endian
#define fourccRIFF 'RIFF'
#define fourccDATA 'data'
#define fourccFMT 'fmt '
#define fourccWAVE 'WAVE'
#define fourccXWMA 'XWMA'
#define fourccDPDS 'dpds'
#endif
#ifndef _XBOX //Little-Endian
#define fourccRIFF 'FFIR'
#define fourccDATA 'atad'
#define fourccFMT ' tmf'
#define fourccWAVE 'EVAW'
#define fourccXWMA 'AMWX'
#define fourccDPDS 'sdpd'
#endif

//=============================================================================
// 初期化
//=============================================================================
HRESULT Sound::Init()
{
	HRESULT hr;

	HANDLE hFile;
	DWORD  dwChunkSize;
	DWORD  dwChunkPosition;
	DWORD  filetype;

	// COMの初期化
	hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	if (FAILED(hr)) {
		CoUninitialize();
		return -1;
	}

	/**** Create XAudio2 ****/
	hr = XAudio2Create(&m_pXAudio2, 0);
	if (FAILED(hr)) {
		CoUninitialize();
		return -1;
	}

	/**** Create Mastering Voice ****/
	hr = m_pXAudio2->CreateMasteringVoice(&m_pMasteringVoice);
	if (FAILED(hr)) {
		if (m_pXAudio2)	m_pXAudio2->Release();
		CoUninitialize();
		return -1;
	}

	/**** Initalize Sound ****/
	int maxCount = static_cast<int>(SOUND_LABEL_MAX);
	for (int i = 0; i < maxCount; i++)
	{
		memset(&m_wfx[i], 0, sizeof(WAVEFORMATEXTENSIBLE));
		memset(&m_buffer[i], 0, sizeof(XAUDIO2_BUFFER));

		// SoundData.h の設定テーブルからファイルパスを取得
		hFile = CreateFileA(g_SoundParamList[i].filename, GENERIC_READ, FILE_SHARE_READ, NULL,
			OPEN_EXISTING, 0, NULL);

		// 1つ読めなくても他の音は鳴らせるようにする。
		// ここでreturnすると、ファイルが1つ欠けただけで全ての音が無音になる
		if (hFile == INVALID_HANDLE_VALUE)
		{
			OutputDebugStringA("[Sound] Failed to open file: ");
			OutputDebugStringA(g_SoundParamList[i].filename);
			OutputDebugStringA("\n");
			continue;
		}

		if (SetFilePointer(hFile, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
		{
			CloseHandle(hFile); // 早期離脱でもハンドルは必ず閉じる
			continue;
		}

		// check the file type, should be fourccWAVE or 'XWMA'
		FindChunk(hFile, fourccRIFF, dwChunkSize, dwChunkPosition);
		ReadChunkData(hFile, &filetype, sizeof(DWORD), dwChunkPosition);
		if (filetype != fourccWAVE)
		{
			CloseHandle(hFile);
			continue;
		}

		FindChunk(hFile, fourccFMT, dwChunkSize, dwChunkPosition);
		ReadChunkData(hFile, &m_wfx[i], dwChunkSize, dwChunkPosition);

		// fill out the audio data buffer with the contents of the fourccDATA chunk
		FindChunk(hFile, fourccDATA, dwChunkSize, dwChunkPosition);
		m_DataBuffer[i].resize(dwChunkSize);
		ReadChunkData(hFile, m_DataBuffer[i].data(), dwChunkSize, dwChunkPosition);

		CloseHandle(hFile);

		// サブミットボイスで利用するサブミットバッファの設定
		// pAudioDataはvectorの内部バッファを指すため、
		// 以降このvectorをresizeするとポインタが無効になる点に注意
		m_buffer[i].AudioBytes = dwChunkSize;
		m_buffer[i].pAudioData = m_DataBuffer[i].data();
		m_buffer[i].Flags = XAUDIO2_END_OF_STREAM;

		if (g_SoundParamList[i].bLoop)
			m_buffer[i].LoopCount = XAUDIO2_LOOP_INFINITE;
		else
			m_buffer[i].LoopCount = 0;

		m_pXAudio2->CreateSourceVoice(&m_pSourceVoice[i], &(m_wfx[i].Format));
	}

	return hr;
}

//=============================================================================
// 開放処理
//=============================================================================
void Sound::Uninit(void)
{
	int maxCount = static_cast<int>(SOUND_LABEL_MAX);
	for (int i = 0; i < maxCount; i++)
	{
		if (m_pSourceVoice[i])
		{
			m_pSourceVoice[i]->Stop(0);
			m_pSourceVoice[i]->FlushSourceBuffers();
			m_pSourceVoice[i]->DestroyVoice();
			m_pSourceVoice[i] = nullptr;
		}
	}

	if (m_pMasteringVoice) {
		m_pMasteringVoice->DestroyVoice();
		m_pMasteringVoice = nullptr;
	}

	if (m_pXAudio2) {
		m_pXAudio2->Release();
		m_pXAudio2 = nullptr;
	}

	// COMの破棄
	CoUninitialize();
}

//=============================================================================
// 再生
//=============================================================================
void Sound::Play(SOUND_LABEL label)
{
	int index = static_cast<int>(label);
	IXAudio2SourceVoice*& pSV = m_pSourceVoice[index];

	if (pSV != nullptr)
	{
		pSV->Stop(0);
		pSV->FlushSourceBuffers();
		pSV->DestroyVoice();
		pSV = nullptr;
	}

	// ソースボイス作成
	m_pXAudio2->CreateSourceVoice(&pSV, &(m_wfx[index].Format));
	pSV->SubmitSourceBuffer(&(m_buffer[index]));

	// 再生
	pSV->Start(0);
}

//=============================================================================
// 停止
//=============================================================================
void Sound::Stop(SOUND_LABEL label)
{
	int index = static_cast<int>(label);
	if (m_pSourceVoice[index] == NULL) return;

	m_pSourceVoice[index]->Stop(0);
	m_pSourceVoice[index]->FlushSourceBuffers();
	m_pSourceVoice[index]->DestroyVoice();
	m_pSourceVoice[index] = nullptr;
}

//=============================================================================
// 一時停止・再開
//=============================================================================
void Sound::Resume(SOUND_LABEL label)
{
	int index = static_cast<int>(label);
	IXAudio2SourceVoice*& pSV = m_pSourceVoice[index];
	if (pSV != nullptr)
	{
		pSV->Start(0);
	}
}

bool Sound::IsPlaying(SOUND_LABEL label)
{
	int index = static_cast<int>(label);
	if (m_pSourceVoice[index] == nullptr) return false;

	XAUDIO2_VOICE_STATE state;
	m_pSourceVoice[index]->GetState(&state);
	// キューにバッファが残っていれば再生中とみなす
	return state.BuffersQueued > 0;
}

//=============================================================================
// ボリューム設定
//=============================================================================
void Sound::SetVolume(SOUND_LABEL label, float volume)
{
	int index = static_cast<int>(label);
	if (m_pSourceVoice[index] != nullptr)
	{
		// XAudio2の機能を使ってボリュームを即座に変更する
		m_pSourceVoice[index]->SetVolume(volume);
	}
}

//=============================================================================
// ユーティリティ関数群
//=============================================================================
HRESULT Sound::FindChunk(HANDLE hFile, DWORD fourcc, DWORD& dwChunkSize, DWORD& dwChunkDataPosition)
{
	HRESULT hr = S_OK;
	if (INVALID_SET_FILE_POINTER == SetFilePointer(hFile, 0, NULL, FILE_BEGIN))
		return HRESULT_FROM_WIN32(GetLastError());
	DWORD dwChunkType;
	DWORD dwChunkDataSize;
	DWORD dwRIFFDataSize = 0;
	DWORD dwFileType;
	DWORD bytesRead = 0;
	DWORD dwOffset = 0;
	while (hr == S_OK)
	{
		DWORD dwRead;
		if (0 == ReadFile(hFile, &dwChunkType, sizeof(DWORD), &dwRead, NULL))
			hr = HRESULT_FROM_WIN32(GetLastError());
		if (0 == ReadFile(hFile, &dwChunkDataSize, sizeof(DWORD), &dwRead, NULL))
			hr = HRESULT_FROM_WIN32(GetLastError());
		switch (dwChunkType)
		{
		case fourccRIFF:
			dwRIFFDataSize = dwChunkDataSize;
			dwChunkDataSize = 4;
			if (0 == ReadFile(hFile, &dwFileType, sizeof(DWORD), &dwRead, NULL))
				hr = HRESULT_FROM_WIN32(GetLastError());
			break;
		default:
			if (INVALID_SET_FILE_POINTER == SetFilePointer(hFile, dwChunkDataSize, NULL, FILE_CURRENT))
				return HRESULT_FROM_WIN32(GetLastError());
		}
		dwOffset += sizeof(DWORD) * 2;
		if (dwChunkType == fourcc)
		{
			dwChunkSize = dwChunkDataSize;
			dwChunkDataPosition = dwOffset;
			return S_OK;
		}
		dwOffset += dwChunkDataSize;
		if (bytesRead >= dwRIFFDataSize) return S_FALSE;
	}
	return S_OK;
}

HRESULT Sound::ReadChunkData(HANDLE hFile, void* buffer, DWORD buffersize, DWORD bufferoffset)
{
	HRESULT hr = S_OK;
	if (INVALID_SET_FILE_POINTER == SetFilePointer(hFile, bufferoffset, NULL, FILE_BEGIN))
		return HRESULT_FROM_WIN32(GetLastError());
	DWORD dwRead;
	if (0 == ReadFile(hFile, buffer, buffersize, &dwRead, NULL))
		hr = HRESULT_FROM_WIN32(GetLastError());
	return hr;
}