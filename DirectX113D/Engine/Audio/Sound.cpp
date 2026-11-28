#include "Engine/Audio/Sound.h"

#include <algorithm>
#include <iostream>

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

namespace
{
    /// @brief 開いたファイルを、どの経路で抜けても閉じる
    class FileHandle
    {
    public:
        explicit FileHandle(HANDLE handle) : m_handle(handle) {}
        ~FileHandle() { if (IsValid()) CloseHandle(m_handle); }

        FileHandle(const FileHandle&) = delete;
        FileHandle& operator=(const FileHandle&) = delete;

        bool IsValid() const { return m_handle != INVALID_HANDLE_VALUE; }
        HANDLE Get() const { return m_handle; }

    private:
        HANDLE m_handle;
    };
}

//=============================================================================
// 初期化
//=============================================================================
HRESULT Sound::Init()
{
    // COM の初期化はここではしない（Application::Init が最初に行う）
    // ここで初期化して失敗時に戻すと、同じ COM を使うテクスチャの読み込みまで壊れるため
    HRESULT hr = XAudio2Create(m_pXAudio2.ReleaseAndGetAddressOf(), 0);
    if (FAILED(hr))
    {
        std::cout << "[Sound Error] Failed to create XAudio2. Sound is disabled." << std::endl;
        Uninit();
        return hr;
    }

    // 音の出力先が無いPCではここで失敗する。音が出ないだけで、ゲームは続ける
    hr = m_pXAudio2->CreateMasteringVoice(&m_pMasteringVoice);
    if (FAILED(hr))
    {
        std::cout << "[Sound Error] No audio output device. Sound is disabled." << std::endl;
        Uninit();
        return hr;
    }

    // 1つ読めなくても、他の音は鳴らせるようにする（ボイスは鳴らす時に作る）
    for (int i = 0; i < LABEL_COUNT; ++i)
    {
        LoadWave(i);
    }
    return S_OK;
}

bool Sound::LoadWave(int index)
{
    const char* fileName = g_SoundParamList[index].filename;
    const auto fail = [fileName](const char* reason)
        {
            std::cout << "[Sound Error] " << reason << ": " << fileName << std::endl;
            return false;
        };

    FileHandle file(CreateFileA(fileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL));
    if (!file.IsValid()) return fail("Failed to open file");

    // チャンクの大きさがファイルより大きければ壊れている（そのまま確保するとメモリが足りずに落ちる）
    const DWORD fileSize = GetFileSize(file.Get(), NULL);
    const auto fitsInFile = [fileSize](DWORD position, DWORD size)
        {
            return static_cast<ULONGLONG>(position) + size <= fileSize;
        };

    DWORD chunkSize = 0;
    DWORD chunkPosition = 0;

    // RIFF の中身が WAVE か確かめる
    DWORD fileType = 0;
    if (FindChunk(file.Get(), fourccRIFF, chunkSize, chunkPosition) != S_OK
        || ReadChunkData(file.Get(), &fileType, sizeof(DWORD), chunkPosition) != S_OK
        || fileType != fourccWAVE)
    {
        return fail("Not a WAVE file");
    }

    // fmt の長さは形式によって違う（16〜40バイト）
    // 入れ物より長い値をそのまま読むとメモリを壊すので、入る分だけ読む
    if (FindChunk(file.Get(), fourccFMT, chunkSize, chunkPosition) != S_OK || !fitsInFile(chunkPosition, chunkSize))
    {
        return fail("Broken fmt chunk");
    }
    m_wfx[index] = {};
    const DWORD formatSize = (std::min)(chunkSize, static_cast<DWORD>(sizeof(WAVEFORMATEXTENSIBLE)));
    if (ReadChunkData(file.Get(), &m_wfx[index], formatSize, chunkPosition) != S_OK)
    {
        return fail("Broken fmt chunk");
    }

    // 音のデータ本体
    if (FindChunk(file.Get(), fourccDATA, chunkSize, chunkPosition) != S_OK
        || chunkSize == 0 || !fitsInFile(chunkPosition, chunkSize))
    {
        return fail("Broken data chunk");
    }
    m_DataBuffer[index].resize(chunkSize);
    if (ReadChunkData(file.Get(), m_DataBuffer[index].data(), chunkSize, chunkPosition) != S_OK)
    {
        m_DataBuffer[index].clear();
        return fail("Broken data chunk");
    }

    // pAudioData は vector の中身を指すので、以降この vector の大きさを変えてはいけない
    m_buffer[index] = {};
    m_buffer[index].AudioBytes = chunkSize;
    m_buffer[index].pAudioData = m_DataBuffer[index].data();
    m_buffer[index].Flags = XAUDIO2_END_OF_STREAM;
    m_buffer[index].LoopCount = g_SoundParamList[index].bLoop ? XAUDIO2_LOOP_INFINITE : 0;
    return true;
}

//=============================================================================
// 開放処理
//=============================================================================
void Sound::Uninit(void)
{
    for (int i = 0; i < LABEL_COUNT; ++i)
    {
        DestroySourceVoice(i);
    }

    if (m_pMasteringVoice)
    {
        m_pMasteringVoice->DestroyVoice();
        m_pMasteringVoice = nullptr;
    }

    // ボイスを全部消してから本体を手放す（逆の順だと、消えた本体のボイスを触ってしまう）
    m_pXAudio2.Reset();
}

//=============================================================================
// 再生
//=============================================================================
void Sound::Play(SOUND_LABEL label)
{
    const int index = static_cast<int>(label);

    // 初期化や読み込みに失敗した音は鳴らさない（ここで止まるとゲームが落ちる）
    if (!CanPlay(index)) return;

    // 鳴っていれば止めて、最初から鳴らし直す
    DestroySourceVoice(index);

    IXAudio2SourceVoice*& pSV = m_pSourceVoice[index];
    if (FAILED(m_pXAudio2->CreateSourceVoice(&pSV, &m_wfx[index].Format)))
    {
        pSV = nullptr;
        return;
    }

    if (FAILED(pSV->SubmitSourceBuffer(&m_buffer[index])))
    {
        DestroySourceVoice(index);
        return;
    }

    pSV->Start(0);
}

//=============================================================================
// 停止
//=============================================================================
void Sound::Stop(SOUND_LABEL label)
{
    const int index = static_cast<int>(label);
    if (index < 0 || index >= LABEL_COUNT) return;

    DestroySourceVoice(index);
}

//=============================================================================
// 一時停止・再開
//=============================================================================
void Sound::Resume(SOUND_LABEL label)
{
    if (IXAudio2SourceVoice* pSV = FindVoice(label))
    {
        pSV->Start(0);
    }
}

bool Sound::IsPlaying(SOUND_LABEL label) const
{
    IXAudio2SourceVoice* pSV = FindVoice(label);
    if (pSV == nullptr) return false;

    XAUDIO2_VOICE_STATE state = {};
    pSV->GetState(&state);

    // キューにバッファが残っていれば再生中とみなす
    return state.BuffersQueued > 0;
}

//=============================================================================
// ボリューム設定
//=============================================================================
void Sound::SetVolume(SOUND_LABEL label, float volume)
{
    if (IXAudio2SourceVoice* pSV = FindVoice(label))
    {
        pSV->SetVolume(volume);
    }
}

//=============================================================================
// ボイスの管理
//=============================================================================
bool Sound::CanPlay(int index) const
{
    if (m_pXAudio2 == nullptr) return false;
    if (index < 0 || index >= LABEL_COUNT) return false;
    return !m_DataBuffer[index].empty();
}

IXAudio2SourceVoice* Sound::FindVoice(SOUND_LABEL label) const
{
    const int index = static_cast<int>(label);
    if (index < 0 || index >= LABEL_COUNT) return nullptr;
    return m_pSourceVoice[index];
}

void Sound::DestroySourceVoice(int index)
{
    IXAudio2SourceVoice*& pSV = m_pSourceVoice[index];
    if (pSV == nullptr) return;

    pSV->Stop(0);
    pSV->FlushSourceBuffers();
    pSV->DestroyVoice();
    pSV = nullptr;
}

//=============================================================================
// ユーティリティ関数群
//=============================================================================
HRESULT Sound::FindChunk(HANDLE hFile, DWORD fourcc, DWORD& dwChunkSize, DWORD& dwChunkDataPosition)
{
    if (SetFilePointer(hFile, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
        return HRESULT_FROM_WIN32(GetLastError());

    DWORD offset = 0;
    while (true)
    {
        DWORD chunkType = 0;
        DWORD chunkDataSize = 0;
        DWORD bytesRead = 0;

        // ファイルの終わりまで読んでも見つからなければ諦める
        // （以前はここを見ておらず、目的のチャンクが無いWAVで無限ループになっていた）
        if (!ReadFile(hFile, &chunkType, sizeof(DWORD), &bytesRead, NULL) || bytesRead != sizeof(DWORD)) return S_FALSE;
        if (!ReadFile(hFile, &chunkDataSize, sizeof(DWORD), &bytesRead, NULL) || bytesRead != sizeof(DWORD)) return S_FALSE;
        offset += sizeof(DWORD) * 2;

        // RIFF の中身は「種類(4バイト)＋子のチャンク」なので、種類の4バイトだけ進んで中へ入る
        // それ以外のチャンクは中身を丸ごと飛ばす
        if (chunkType == fourccRIFF)
        {
            chunkDataSize = sizeof(DWORD);
        }

        if (chunkType == fourcc)
        {
            dwChunkSize = chunkDataSize;
            dwChunkDataPosition = offset;
            return S_OK;
        }

        if (SetFilePointer(hFile, static_cast<LONG>(chunkDataSize), NULL, FILE_CURRENT) == INVALID_SET_FILE_POINTER)
            return HRESULT_FROM_WIN32(GetLastError());
        offset += chunkDataSize;
    }
}

HRESULT Sound::ReadChunkData(HANDLE hFile, void* buffer, DWORD buffersize, DWORD bufferoffset)
{
    if (SetFilePointer(hFile, static_cast<LONG>(bufferoffset), NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
        return HRESULT_FROM_WIN32(GetLastError());

    DWORD bytesRead = 0;
    if (!ReadFile(hFile, buffer, buffersize, &bytesRead, NULL))
        return HRESULT_FROM_WIN32(GetLastError());

    // 途中でファイルが終わっていたら、壊れたファイルとして扱う
    return (bytesRead == buffersize) ? S_OK : E_FAIL;
}