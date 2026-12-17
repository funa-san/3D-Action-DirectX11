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

    // 音源の左右の振り分けに使う、出力のチャンネル数
    XAUDIO2_VOICE_DETAILS details = {};
    m_pMasteringVoice->GetVoiceDetails(&details);
    m_outputChannels = details.InputChannels;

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

    for (auto& [id, emitter] : m_emitters)
    {
        emitter.voice->Stop(0);
        emitter.voice->DestroyVoice();
    }
    m_emitters.clear();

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

    // 鳴らし直したら音量は 1 に戻る（BGM を切っていれば 0 で鳴らす）
    m_volume[index] = 1.0f;
    pSV->SetVolume(EffectiveVolume(index));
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
        const int index = static_cast<int>(label);
        m_volume[index] = volume;
        pSV->SetVolume(EffectiveVolume(index));
    }
}

void Sound::SetBgmEnabled(bool isEnabled)
{
    m_isBgmEnabled = isEnabled;

    // 鳴っている BGM の音量を、すぐに切り替える
    for (int i = 0; i < LABEL_COUNT; ++i)
    {
        if (!g_SoundParamList[i].isBgm || m_pSourceVoice[i] == nullptr) continue;
        m_pSourceVoice[i]->SetVolume(EffectiveVolume(i));
    }
}

float Sound::EffectiveVolume(int index) const
{
    if (g_SoundParamList[index].isBgm && !m_isBgmEnabled) return 0.0f;
    return m_volume[index];
}

//=============================================================================
// 音源（同じ音を何か所でも鳴らす）
//=============================================================================
SoundEmitterId Sound::CreateEmitter(SOUND_LABEL label)
{
    const int index = static_cast<int>(label);
    if (!CanPlay(index)) return 0;

    IXAudio2SourceVoice* voice = nullptr;
    if (FAILED(m_pXAudio2->CreateSourceVoice(&voice, &m_wfx[index].Format)))
    {
        return 0;
    }

    // 音のデータはラベルのものをそのまま使う（読み込み直さない。消えるのは Uninit の後）
    if (FAILED(voice->SubmitSourceBuffer(&m_buffer[index])))
    {
        voice->DestroyVoice();
        return 0;
    }

    // 聞こえない大きさで鳴らし始める（大きさは、毎フレーム SetEmitter で決める）
    voice->SetVolume(0.0f);
    voice->Start(0);

    const SoundEmitterId id = m_nextEmitterId++;
    if (m_nextEmitterId == 0) m_nextEmitterId = 1; // 一周しても 0 は使わない
    m_emitters[id] = Emitter{ voice, (std::max)(1u, static_cast<UINT32>(m_wfx[index].Format.nChannels)) };
    return id;
}

void Sound::SetEmitter(SoundEmitterId id, float volume, float pan)
{
    const auto it = m_emitters.find(id);
    if (it == m_emitters.end()) return;
    const Emitter& emitter = it->second;

    emitter.voice->SetVolume((std::max)(0.0f, volume));

    // 出力が1チャンネルなら、左右は無い
    if (m_outputChannels < 2) return;

    // 真ん中で左右とも 1（自車の音と同じ大きさ）。片方へ振るほど、反対の耳を小さくする
    const float clamped = (std::clamp)(pan, -1.0f, 1.0f);
    const float left = (std::min)(1.0f, 1.0f - clamped);
    const float right = (std::min)(1.0f, 1.0f + clamped);

    // 行列は [出力のチャンネル × 音のチャンネル]。前の左(0)と右(1)だけに振り、他（センターなど）には出さない
    // 要素の位置は「音のチャンネル数 × 出力の番号 ＋ 音の番号」（XAudio2 の決まり）
    const UINT32 src = emitter.sourceChannels;
    std::vector<float> matrix(static_cast<size_t>(src) * m_outputChannels, 0.0f);
    if (src == 1)
    {
        matrix[0] = left;  // 音 → 左
        matrix[1] = right; // 音 → 右
    }
    else
    {
        matrix[0] = left;        // 音の左 → 左
        matrix[src + 1] = right; // 音の右 → 右
    }
    emitter.voice->SetOutputMatrix(nullptr, src, m_outputChannels, matrix.data());
}

void Sound::DestroyEmitter(SoundEmitterId id)
{
    const auto it = m_emitters.find(id);
    if (it == m_emitters.end()) return;

    it->second.voice->Stop(0);
    it->second.voice->DestroyVoice();
    m_emitters.erase(it);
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

Sound& Sound::Instance()
{
    static Sound instance;
    return instance;
}
