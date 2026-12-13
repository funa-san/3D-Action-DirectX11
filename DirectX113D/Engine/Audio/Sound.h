/**
 * @file Sound.h
 * @brief XAudio2を用いたサウンド再生・管理を行うシングルトンクラス
 * @details
 * 初期化やファイルの読み込みに失敗しても、その音が鳴らないだけでゲームは止めない。
 * COM の初期化はアプリ（Application::Init）が行う（テクスチャの読み込みも COM を使うため）。
 */
#pragma once
#include <xaudio2.h>
#include <wrl/client.h>
#include <unordered_map>
#include <vector>
#include "Engine/Audio/SoundData.h"
#include "Engine/Audio/ISoundPlayer.h"

#pragma comment(lib, "xaudio2.lib")

 /**
  * @class Sound
  * @brief サウンドシステムの初期化、再生、停止、解放を統合管理するクラス（ISoundPlayer の本物）
  * @details ゲームの側はこのクラスを直接使わず、ISoundPlayer を通して使う。Instance を呼ぶのは Application だけ
  */
class Sound : public ISoundPlayer {
private:
    static constexpr int LABEL_COUNT = static_cast<int>(SOUND_LABEL_MAX); ///< サウンドの数

    Microsoft::WRL::ComPtr<IXAudio2> m_pXAudio2;           ///< XAudio2メインインターフェース（COM なので ComPtr が解放する）
    // ボイスは COM ではなく DestroyVoice で消すものなので、生のポインタのまま持つ（Uninit で消す）
    IXAudio2MasteringVoice* m_pMasteringVoice = nullptr;   ///< マスターボイス
    IXAudio2SourceVoice* m_pSourceVoice[LABEL_COUNT] = {}; ///< 各サウンドのソースボイス（鳴らしている間だけある）
    WAVEFORMATEXTENSIBLE m_wfx[LABEL_COUNT] = {};          ///< WAVフォーマット情報
    XAUDIO2_BUFFER m_buffer[LABEL_COUNT] = {};             ///< オーディオバッファ
    std::vector<BYTE> m_DataBuffer[LABEL_COUNT];           ///< 読み込んだ音声データ（空なら読み込めていない）

    /// @brief 音源1つ（音のデータはラベルのものを共有し、ボイスだけを別に持つ）
    struct Emitter
    {
        IXAudio2SourceVoice* voice = nullptr;
        UINT32 sourceChannels = 1; ///< 音のデータのチャンネル数（左右の振り分けに使う）
    };
    std::unordered_map<SoundEmitterId, Emitter> m_emitters; ///< 今ある音源
    SoundEmitterId m_nextEmitterId = 1;                     ///< 次に渡す番号（0 は「無い」なので使わない）
    UINT32 m_outputChannels = 2;                            ///< 出力のチャンネル数（マスターボイスの入力）
    bool m_isBgmEnabled = true;                             ///< BGM を鳴らすか（切った間は、BGM を音量 0 で鳴らし続ける）
    float m_volume[LABEL_COUNT] = {};                       ///< 頼まれた音量（BGM を切っている間も覚えておき、戻した時に使う）

    /// @brief BGM を切っていれば 0、そうでなければ頼まれた音量
    float EffectiveVolume(int index) const;

    /**
     * @brief WAVファイルを1つ読み込み、再生用のバッファを用意する
     * @param index 読み込むサウンドの番号
     * @return 読み込めたら true
     */
    bool LoadWave(int index);

    /**
     * @brief 鳴らせる状態か（XAudio2 の初期化に成功し、そのファイルを読み込めているか）
     * @param index サウンドの番号
     */
    bool CanPlay(int index) const;

    /**
     * @brief 今あるソースボイスを返す
     * @return 番号が範囲外か、鳴らしていなければ nullptr
     */
    IXAudio2SourceVoice* FindVoice(SOUND_LABEL label) const;

    /**
     * @brief ソースボイスを止めて破棄する（無ければ何もしない）
     * @param index サウンドの番号
     */
    void DestroySourceVoice(int index);

    HRESULT FindChunk(HANDLE hFile, DWORD fourcc, DWORD& dwChunkSize, DWORD& dwChunkDataPosition);
    HRESULT ReadChunkData(HANDLE hFile, void* buffer, DWORD buffersize, DWORD bufferoffset);

    // シングルトンパターンのため、コンストラクタやコピーを隠蔽
    Sound() = default;
    ~Sound() override = default;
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
     * @brief XAudio2 の初期化と、全サウンドファイルの読み込みを行う
     * @details COM はこれより前に初期化しておくこと。失敗しても、以後の Play などは何もしないだけで落ちない
     * @return HRESULT 処理結果 (S_OKで成功)
     */
    HRESULT Init(void);

    /**
     * @brief サウンドシステムおよび全リソースの解放を行う（初期化していなくても呼んでよい）
     */
    void Uninit(void);

    /**
     * @brief 指定したサウンドを最初から再生する
     * @param label 再生するサウンドのラベル
     */
    void Play(SOUND_LABEL label) override;

    /**
     * @brief 指定したサウンドを停止する
     * @param label 停止するサウンドのラベル
     */
    void Stop(SOUND_LABEL label) override;

    /**
     * @brief 指定したサウンドの再生を再開する
     * @param label 再開するサウンドのラベル
     */
    void Resume(SOUND_LABEL label) override;

    /// @brief 現在その音が鳴っているか
    bool IsPlaying(SOUND_LABEL label) const override;

    /// @brief 音量を変更する（鳴らしていない音には何もしない）
    void SetVolume(SOUND_LABEL label, float volume) override;

    /// @brief BGM を鳴らすか（切ると BGM を音量 0 にする。止めないので、戻すと続きから聞こえる）
    void SetBgmEnabled(bool isEnabled) override;
    bool IsBgmEnabled() const override { return m_isBgmEnabled; }

    /// @brief 音源を作り、音量 0 で鳴らし始める（鳴らせなければ 0）
    SoundEmitterId CreateEmitter(SOUND_LABEL label) override;

    /// @brief 音源の大きさと左右を変える（左右は出力の前の左と右だけに振る）
    void SetEmitter(SoundEmitterId id, float volume, float pan) override;

    /// @brief 音源を止めて消す
    void DestroyEmitter(SoundEmitterId id) override;
};