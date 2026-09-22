/**
 * @file Sound.h
 * @brief XAudio2を用いたサウンド再生・管理を行うシングルトンクラス
 */
#pragma once
#include <xaudio2.h>
#include <vector>
#include "SoundData.h"

#pragma comment(lib, "xaudio2.lib")

 /**
  * @class Sound
  * @brief サウンドシステムの初期化、再生、停止、解放を統合管理するクラス
  */
class Sound {
private:
    IXAudio2* m_pXAudio2 = nullptr;                        ///< XAudio2メインインターフェース
    IXAudio2MasteringVoice* m_pMasteringVoice = nullptr;    ///< マスターボイス
    IXAudio2SourceVoice* m_pSourceVoice[static_cast<int>(SOUND_LABEL_MAX)] = {};       ///< 各サウンドのソースボイス
    WAVEFORMATEXTENSIBLE m_wfx[static_cast<int>(SOUND_LABEL_MAX)] = {};                ///< WAVフォーマット情報
    XAUDIO2_BUFFER m_buffer[static_cast<int>(SOUND_LABEL_MAX)] = {};                   ///< オーディオバッファ
    std::vector<BYTE> m_DataBuffer[static_cast<int>(SOUND_LABEL_MAX)];                 ///< 読み込んだ音声データの生バイナリ

    HRESULT FindChunk(HANDLE hFile, DWORD fourcc, DWORD& dwChunkSize, DWORD& dwChunkDataPosition);
    HRESULT ReadChunkData(HANDLE hFile, void* buffer, DWORD buffersize, DWORD bufferoffset);

    // シングルトンパターンのため、コンストラクタやコピーを隠蔽
    Sound() = default;
    ~Sound() = default;
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

public:
    /**
     * @brief Soundクラスの唯一のインスタンスを取得する
     * @return Sound& インスタンスの参照
     */
    static Sound& Instance()
    {
        static Sound instance;
        return instance;
    }

    /**
     * @brief サウンドシステムの初期化および全サウンドファイルのロードを行う
     * @return HRESULT 処理結果 (S_OKで成功)
     */
    HRESULT Init(void);

    /**
     * @brief サウンドシステムおよび全リソースの解放を行う
     */
    void Uninit(void);

    /**
     * @brief 指定したサウンドを再生する
     * @param label 再生するサウンドのラベル
     */
    void Play(SOUND_LABEL label);

    /**
     * @brief 指定したサウンドを停止する
     * @param label 停止するサウンドのラベル
     */
    void Stop(SOUND_LABEL label);

    /**
     * @brief 指定したサウンドの再生を再開する
     * @param label 再開するサウンドのラベル
     */
    void Resume(SOUND_LABEL label);

    // 現在その音が鳴っているかを判定する
    bool IsPlaying(SOUND_LABEL label);

    // 音量を変更する
    void SetVolume(SOUND_LABEL label, float volume);
};