#pragma once
#include <d3d11.h>
#include <cassert>
#include "Engine/Scene/SceneServices.h"

/**
 * @class Scene
 * @brief 1つの画面（タイトル・ロビー・レース・リプレイ）の基底クラス
 * @details
 * シーンは、その画面で使う物をすべて持つ持ち主になる。シーンが消えると、持っている物もまとめて消える。
 * 作る・切り替えるのは SceneManager（ChangeScene で予約し、Update の最後で切り替える）。
 *
 * 呼ばれる順番
 * 1. SetServices（予約した時。外の窓口を受け取る）
 * 2. Init（切り替えた時に1回）
 * 3. 毎フレーム Update → Draw → DrawUI → DrawSubWindows
 * 4. デストラクタ（次のシーンに切り替わった時）
 */
class Scene
{
public:
	/// @brief 派生クラスを基底クラスの unique_ptr で持つので、仮想にする
	virtual ~Scene() = default;

	/**
	 * @brief 初期化（SceneManager が切り替えた時に1回呼ぶ。外の窓口はもう使える）
	 * @param device モデルやテクスチャの読み込みに使う D3D11 デバイス
	 */
	virtual void Init(ID3D11Device* device) = 0;

	/**
	 * @brief 毎フレームの更新（このシーンの処理の順番は、この中で決める）
	 * @param dt 前のフレームからの経過時間（秒）。Application の TimeManager が測り、SceneManager が渡す
	 */
	virtual void Update(float dt) = 0;

	/**
	 * @brief 3Dの描画（ポストプロセスの対象になる）
	 * @details ブルームや色収差を掛けたいものはここで描画します。
	 */
	virtual void Draw(ID3D11DeviceContext* context) = 0;

	/**
	 * @brief 2D UIの描画（ポストプロセスの後、バックバッファへ直接描く）
	 * @details
	 * ブラーや色収差が掛かると文字が読めなくなるため、UIはこちらに分離します。
	 * 実装しないシーンのために純粋仮想にはしていません。
	 * この中では Sprite2D::Draw を呼ぶだけで、1280x720 の画面の座標の平行投影で描かれる
	 * （SpriteManager の Begin と End は SceneManager が前後で呼ぶので、書かなくてよい）
	 */
	virtual void DrawUI(ID3D11DeviceContext* context) {}

	/**
	 * @brief ゲームとは別のウィンドウの描画（ゲームの画面を表示した後に呼ぶ。別のウィンドウを開くシーンだけが実装する）
	 */
	virtual void DrawSubWindows(ID3D11DeviceContext* context) {}

	/**
	 * @brief 画面の右側にエディタのパネル（Inspector など）が使っている幅
	 * @details ゲーム画面はこの幅を除いた左側に、縦横比を保って収める。パネルのないシーンは 0
	 * @return 幅（ピクセル）
	 */
	virtual float GetEditorPanelWidth() const { return 0.0f; }

	/**
	 * @brief 外の窓口を受け取る（SceneManager が ChangeScene で予約した時に呼ぶ。Init より前）
	 * @details シーンは窓口をコンストラクタで受け取らない。シーンを作る所がどこでも、渡すのは SceneManager の1か所になる
	 */
	void SetServices(const SceneServices& services) { m_services = services; }

protected:
	/// @brief レース中の通信の窓口（Init より後で使う）
	IRaceNetwork& RaceNetwork() const { assert(m_services.raceNetwork); return *m_services.raceNetwork; }

	/// @brief ロビーの通信の窓口（Init より後で使う）
	ILobbyNetwork& LobbyNetwork() const { assert(m_services.lobbyNetwork); return *m_services.lobbyNetwork; }

	/// @brief 接続の様子（「切れた」「入室を断られた」のお知らせに使う。Init より後で使う）
	const IConnectionStatus& ConnectionStatus() const { assert(m_services.connectionStatus); return *m_services.connectionStatus; }

	/// @brief 通信の計測と悪い回線の再現の設定（開発用の数字。Init より後で使う）
	const NetworkDiagnostics& NetworkDiagnosticsView() const { assert(m_services.networkDiagnostics); return *m_services.networkDiagnostics; }

	/// @brief 効果音と BGM の窓口（Init より後で使う）
	ISoundPlayer& SoundPlayer() const { assert(m_services.sound); return *m_services.sound; }

	/// @brief キーボードとコントローラーの窓口（Init より後で使う）
	IInputDevice& InputDevice() const { assert(m_services.input); return *m_services.input; }

	/// @brief 今の時刻を読む窓口（Init より後で使う）
	const IClock& Clock() const { assert(m_services.clock); return *m_services.clock; }

	/// @brief ゲームの中で走る bot（持ち主は Application。Init より後で使う）
	LocalBotManager& LocalBots() const { assert(m_services.localBots); return *m_services.localBots; }

	/// @brief bot の視点のウィンドウ（持ち主は Application。Init より後で使う）
	BotViewSet& BotViews() const { assert(m_services.botViews); return *m_services.botViews; }

	/// @brief 開発用の画面に渡す、通信の中身（無ければ nullptr）
	MultiplayerManager* NetworkDevTools() const { return m_services.networkDevTools; }

private:
	SceneServices m_services; ///< 外の窓口（SceneManager が渡す。持ち主は Application）
};
