#include "GameSceneUI.h"
#include "ISoundPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
    /// @brief 色（r, g, b）
    struct Rgb { float r, g, b; };

    // 誰か（1P〜4P）と、何位か（金・銀・銅・灰）の色。画像（ui2_player / ui2_rank）と同じ値
    constexpr Rgb RANK_COLORS[4] = { { 0.94f, 0.77f, 0.23f }, { 0.83f, 0.85f, 0.87f }, { 0.82f, 0.52f, 0.28f }, { 0.55f, 0.58f, 0.64f } };
    constexpr Rgb PLATE_COLOR = { 0.04f, 0.05f, 0.06f }; // ほぼ黒
    constexpr Rgb INK_COLOR = { 0.04f, 0.05f, 0.06f };   // 白い板の上の文字
    constexpr Rgb SPEED_HOT = { 0.85f, 0.15f, 0.17f };   // 速度の目盛りの上の方（赤）

    // スピードメーターの画像から測った角度（画面の右を 0°、時計回りが +。画像を描き直したらここも測り直す）
    constexpr float SPEED_MAX_KMH = 220.0f;       ///< 文字盤のいちばん上の目盛り（UpdateSpeed の上限と同じ）
    constexpr float METER_ZERO_DEG = 45.0f;       ///< 0 km/h の目盛り（右下）
    constexpr float METER_SWEEP_DEG = 270.0f;     ///< 0 から 220 km/h までに回る角度（時計回り。20km/h ごとに約 24.5°）
    constexpr float NEEDLE_IMAGE_DEG = 35.94f;    ///< 針の画像がそのままで指している向き
    constexpr float METER_RED_ZONE_KMH = 180.0f;  ///< 文字盤の赤い帯が始まる速さ（数字もここから赤くする）
    constexpr Rgb METER_RED = { 1.0f, 0.16f, 0.16f }; ///< 文字盤の赤（180〜220 の数字）に合わせた赤
}


void GameSceneUI::Init(ID3D11Device* device, ISoundPlayer& sound)
{
    // 順位のバーがスライドしてくる時の音を鳴らす窓口
    m_sound = &sound;

    // レイアウトをJSONから読み込む（無ければ既定値）
    m_layout = GameSceneUILayout::LoadOrDefault(m_uiConfigPath);

    // 画像の並び（格子）は前の画像と同じにしてあるので、切り出し方はそのまま使える（UI2 の画像）
    // スピードメーターUIの初期化（1〜9, 0 が横に並ぶ）
    m_speedSprite = std::make_unique<Sprite2D>();
    m_speedSprite->Load(device, "Asset/Texture/UI2/ui2_speed_digits.png");

    // ラップカウンターUIの初期化（1, 2, 3, / が横に並ぶ）
    m_lapSprite = std::make_unique<Sprite2D>();
    m_lapSprite->Load(device, "Asset/Texture/UI2/ui2_lap_digits.png");

    // ランキングUIの初期化（2×2 で 1位〜4位）
    m_rankSprite = std::make_unique<Sprite2D>();
    m_rankSprite->Load(device, "Asset/Texture/UI2/ui2_rank.png");

    // カウントダウンUIの初期化（上の段に 3, 2, 1、下の段に GO!）
    m_countdownSprite = std::make_unique<Sprite2D>();
    m_countdownSprite->Load(device, "Asset/Texture/UI2/ui2_countdown.png");

	// ゴールUIの初期化
    m_goalSprite = std::make_unique<Sprite2D>();
    m_goalSprite->Load(device, "Asset/Texture/UI2/ui2_finish.png");

    // ランキングUIの初期化（縦に 1P〜4P）
    m_playerUISprite = std::make_unique<Sprite2D>();
    m_playerUISprite->Load(device, "Asset/Texture/UI2/ui2_player.png");

    // 縦に 1位〜4位の帯
    m_rankingBarSprite = std::make_unique<Sprite2D>();
    m_rankingBarSprite->Load(device, "Asset/Texture/UI2/ui2_result_bar.png");

    // タイムの数字（7×2。「.」と「+」を足した）
    m_timeUISprite = std::make_unique<Sprite2D>();
    m_timeUISprite->Load(device, "Asset/Texture/UI2/ui2_time_digits.png");

    // 板・帯・目盛り・小さな文字（白い画像は描く時に色を掛ける）
    m_plateSprite = std::make_unique<Sprite2D>();
    m_plateSprite->Load(device, "Asset/Texture/UI2/ui2_plate.png");
    m_plateLeftSprite = std::make_unique<Sprite2D>();
    m_plateLeftSprite->Load(device, "Asset/Texture/UI2/ui2_plate_left.png");
    m_bandSprite = std::make_unique<Sprite2D>();
    m_bandSprite->Load(device, "Asset/Texture/UI2/ui2_band.png");
    m_bandSprite->SetOriginCenter(); // 中心で傾ける
    // 丸いスピードメーター。元の 1024px を 512px に縮めてある（SpriteBatch はミップマップ無しで縮めると細い目盛りがちらつくため）
    m_meterDialSprite = std::make_unique<Sprite2D>();
    m_meterDialSprite->Load(device, "Asset/Texture/UI2/ui2_meter_dial.png");
    m_meterDialSprite->SetOriginCenter();
    m_meterNeedleSprite = std::make_unique<Sprite2D>();
    m_meterNeedleSprite->Load(device, "Asset/Texture/UI2/ui2_meter_needle.png");
    m_meterNeedleSprite->SetOriginCenter(); // 針の軸は画像の真ん中
    m_labelSprite = std::make_unique<Sprite2D>();
    m_labelSprite->Load(device, "Asset/Texture/UI2/ui2_labels.png");
    m_whiteSprite = std::make_unique<Sprite2D>();
    m_whiteSprite->Load(device, "Asset/Texture/UI2/ui2_white.png");
    m_edgeSprite = std::make_unique<Sprite2D>();
    m_edgeSprite->Load(device, "Asset/Texture/UI2/ui2_edge.png");
    m_itemIconSprite = std::make_unique<Sprite2D>();
    m_itemIconSprite->Load(device, "Asset/Texture/UI2/ui2_item_icons.png");
    m_text.Init(device);

    m_selectUISprite = std::make_unique<Sprite2D>();
    m_selectUISprite->Load(device, "Asset/Texture/UI2/ui2_select.png"); // 文字だけ（縦に3つ）。板は描く時に敷く

    // 初期状態の表示設定
    UpdateLap(1);
    UpdateSpeed(0);
}

void GameSceneUI::Update(float dt)
{
    // ImGuiからのリプレイボタンでオンになったテスト再生の時間を進める
    if (m_isTestPlaying)
    {
        m_testCountdownTimer -= dt;
        // -1.0秒（GO!!のフェードアウト完了）で再生終了
        if (m_testCountdownTimer <= -1.0f)
        {
            m_isTestPlaying = false;
        }
    }
    // GOALのテスト再生用タイマーを進める
    if (m_isTestGoalPlaying)
    {
        m_testGoalTimer -= dt;
        if (m_testGoalTimer <= 0.0f) m_isTestGoalPlaying = false;
    }

    // 針は今の速さへ指数的に近づける（フレームの長さが変わっても同じ速さで追いつく）。
    // 速さは 1 フレームごとに細かく揺れるので、そのまま針に出すと震えて見える
    const float target = m_isMeterPreview ? m_meterPreviewKmH : m_targetSpeedKmH;
    const float smoothSec = m_layout.meterNeedleSmoothSec;
    const float follow = (smoothSec > 0.0f) ? 1.0f - std::exp(-dt / smoothSec) : 1.0f;
    m_meterSpeedKmH += (target - m_meterSpeedKmH) * follow;

    // 数字も針と同じ値から出す（針と数字が食い違わないように）
    m_currentSpeedKmH = std::clamp(static_cast<int>(std::lround(m_meterSpeedKmH)), 0, static_cast<int>(SPEED_MAX_KMH));
}

void GameSceneUI::UpdateSpeed(float speedKmH)
{
    m_targetSpeedKmH = std::clamp(speedKmH, 0.0f, SPEED_MAX_KMH);
}

void GameSceneUI::UpdateLap(int currentLap)
{
    // 1〜3の範囲に収めて保存する
    m_currentLap = std::clamp(currentLap, 1, 3);
}

void GameSceneUI::UpdateRank(int rank)
{
    if (!m_rankSprite) return;

    // 順位を1〜4の範囲に収める（安全対策）
    rank = std::clamp(rank, 1, 4);

    // 縦2行 × 横2列 のレイアウト
    const int COLUMNS = 2;
    const int ROWS = 2;

    const float FRAME_WIDTH = 1.0f / COLUMNS;  // 0.5f (半分)
    const float FRAME_HEIGHT = 1.0f / ROWS;    // 0.5f (半分)

    // rankが 1ならインデックス0(0,0)、2なら1(1,0)、3なら2(0,1)、4なら3(1,1)
    int index = rank - 1;

    // 列（X方向）と行（Y方向）のインデックスを計算
    int col = index % COLUMNS;
    int row = index / COLUMNS;

    // 左上(u, v)の座標を計算
    float uLeft = col * FRAME_WIDTH;
    float vTop = row * FRAME_HEIGHT;

    // 切り取る範囲を指定
    m_rankSprite->SetUVRect(uLeft, vTop, FRAME_WIDTH, FRAME_HEIGHT);
}

void GameSceneUI::UpdateRankingTimer(float dt, bool isRanking)
{
    // ImGuiのテスト再生中の場合はそちらを優先
    if (m_isTestRankingPlaying)
    {
        m_rankingAnimTimer += dt;
        return;
    }

    // ランキング画面に入った瞬間に、タイマーとSEの記録を戻す
    if (isRanking && !m_wasRanking)
    {
        m_rankingAnimTimer = 0.0f;
        m_rankingSePlayed.fill(false);
    }

    // ランキング画面中はずっとタイマーを進める
    if (isRanking)
    {
        m_rankingAnimTimer += dt;
    }

    m_wasRanking = isRanking;
}

void GameSceneUI::SetLapUV(Sprite2D* sprite, int index)
{
    if (!sprite) return;

    const int COLUMNS = 4;
    const int ROWS = 1;

    const float FRAME_WIDTH = 1.0f / COLUMNS;  // 0.25f (1/4)
    const float FRAME_HEIGHT = 1.0f / ROWS;    // 1.0f

    int col = index % COLUMNS; // 0, 1, 2
    int row = index / COLUMNS; // 0, 1

    float uLeft = col * FRAME_WIDTH;
    float vTop = row * FRAME_HEIGHT;
    float uRight = uLeft + FRAME_WIDTH;
    float vBottom = vTop + FRAME_HEIGHT;

    sprite->SetUVRect(uLeft, vTop, FRAME_WIDTH, FRAME_HEIGHT);
}

void GameSceneUI::SetSpeedUV(Sprite2D* sprite, int number)
{
    if (!sprite) return;

    // 1列に並んだ画像用のUV切り取り
    int uvIndex = (number == 0) ? 9 : (number - 1);
    sprite->SetUVRect(uvIndex * 0.1f, 0.0f, 0.1f, 1.0f);
}

void GameSceneUI::SetPlayerUV(Sprite2D* sprite, int playerIndex)
{
    if (!sprite) return;
    // 縦に4分割 (1枠の高さは 0.25f)
    playerIndex = std::clamp(playerIndex, 0, 3);
    sprite->SetUVRect(0.0f, playerIndex * 0.25f, 1.0f, 0.25f);
}

void GameSceneUI::SetRankingBarUV(Sprite2D* sprite, int rankIndex)
{
    if (!sprite) return;
    // 縦に4分割 (1枠の高さは 0.25f)
    rankIndex = std::clamp(rankIndex, 0, 3);
    sprite->SetUVRect(0.0f, rankIndex * 0.25f, 1.0f, 0.25f);
}

void GameSceneUI::SetTimeUV(Sprite2D* sprite, char character)
{
    if (!sprite) return;

    // 横7列、縦2行 (1枠の幅1/7、高さ1/2)。上の段 1〜6, +、下の段 7, 8, 9, 0, :, -, .
    const float w = 1.0f / 7.0f;
    const float h = 1.0f / 2.0f;

    int col = 0;
    int row = 0;

    if (character >= '1' && character <= '6')
    {
        col = character - '1';
        row = 0;
    }
    else if (character == '+')
    {
        col = 6;
        row = 0;
    }
    else if (character == '.')
    {
        col = 6;
        row = 1;
    }
    else if (character >= '7' && character <= '9')
    {
        col = character - '7';
        row = 1;
    }
    else if (character == '0') 
    {
        col = 3; 
        row = 1;
    }
    else if (character == ':') 
    {
        col = 4;
        row = 1;
    }
    else if (character == '-') 
    {
        col = 5;
        row = 1;
    }

    sprite->SetUVRect(col * w, row * h, w, h);
}

void GameSceneUI::Draw(int state)
{
    // スピードメーターはカウントダウン(1)～レース中(3)のみ表示（エディタのプレビュー中はいつでも）
    bool showSpeed = (state >= 1 && state <= 3) || m_isMeterPreview;

    // ラップと順位はカウントダウン(1)～ゴール直後(4)まで表示
    bool showRankAndLap = (state >= 1 && state <= 4);

    // --- スピードメーターの描画（文字盤・数字・km/h・針） ---
    if (m_speedSprite && m_meterDialSprite && m_meterNeedleSprite && showSpeed)
    {
        DrawSpeed();
    }

    // --- 左上の順位表 ---
    if (showRankAndLap)
    {
        DrawStandings();
    }

    // --- 左下のアイテム（走っている間だけ。出すかは GameScene が UpdateItem で決める） ---
    DrawItem();

    // --- 上の真ん中の、先読みの見比べ（F3 の時だけ） ---
    DrawCompare();

    // --- ラップカウンターの描画 ---
    if (m_lapSprite && showRankAndLap)
    {
        // 数字の下に黒い板を敷き、左に「LAP」
        DrawTinted(m_plateSprite.get(), m_layout.lapPlatePos.x, m_layout.lapPlatePos.y,
            m_layout.lapPlateScale.x, m_layout.lapPlateScale.y, 0.04f, 0.05f, 0.06f, m_layout.plateAlpha);
        DrawLabel(Label::Lap, m_layout.lapLabelPos.x, m_layout.lapLabelPos.y, 1.0f, 1.0f, 1.0f, 0.7f);

        m_lapSprite->SetScale(m_layout.lapScale, m_layout.lapScale);
        m_lapSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        // 現在のラップの描画
        m_lapSprite->SetPos(m_layout.lapPos.x, m_layout.lapPos.y);
        SetLapUV(m_lapSprite.get(), m_currentLap - 1);
        m_lapSprite->Draw();

        // スラッシュ 「/」 の描画
        m_lapSprite->SetPos(
            m_layout.lapPos.x + (m_layout.lapSlashOffset.x * m_layout.lapScale),
            m_layout.lapPos.y + (m_layout.lapSlashOffset.y * m_layout.lapScale)
        );
        SetLapUV(m_lapSprite.get(), 3);
        m_lapSprite->Draw();

        // 最大ラップ 「3」 の描画
        m_lapSprite->SetPos(
            m_layout.lapPos.x + (m_layout.lapMaxOffset.x * m_layout.lapScale),
            m_layout.lapPos.y + (m_layout.lapMaxOffset.y * m_layout.lapScale)
        );
        SetLapUV(m_lapSprite.get(), 2);
        m_lapSprite->Draw();
    }

    // 順位の描画（右端に付けた板の上）
    if (m_rankSprite && showRankAndLap)
    {
        DrawTinted(m_plateLeftSprite.get(), m_layout.rankPlatePos.x, m_layout.rankPlatePos.y,
            m_layout.rankPlateScale.x, m_layout.rankPlateScale.y, 0.04f, 0.05f, 0.06f, m_layout.plateAlpha);

        m_rankSprite->SetScale(m_layout.rankScale, m_layout.rankScale);
        m_rankSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        m_rankSprite->SetPos(m_layout.rankPos.x, m_layout.rankPos.y);
        m_rankSprite->Draw();
    }

    // テスト再生中の場合は、本編の状態とは無関係にカウントダウンを描画する
    if (m_isTestPlaying)
    {
        // タイマーが0以上ならカウントダウン(状態1)、0未満ならGO!!(状態2)として強制描画
        int mockState = (m_testCountdownTimer > 0.0f) ? 1 : 2;
        DrawCountdown(mockState, m_testCountdownTimer);
    }
    // GOALのテスト再生描画
    if (m_isTestGoalPlaying)
    {
        DrawGoal(m_testGoalTimer);
    }
    // ランキングUIのテスト表示
    if (m_isTestRankingPlaying)
    {
        // ダミーのランキングデータとタイムを作成
        std::array<int, 4> dummyRank = { 0, 1, 2, 3 }; // 1P, 2P, 3P, 4P
        std::array<float, 4> dummyTime = { 65.21f, 72.45f, 85.99f, -1.0f };
        DrawRanking(dummyRank, dummyTime);
    }
}

namespace
{
    // ---- 演出の動き（0〜1 の進み具合を、動きの形に変える） ----
    float Clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
    float Lerp(float a, float b, float t) { return a + (b - a) * t; }

    /// @brief 速く出て、ゆっくり止まる
    float EaseOutCubic(float t)
    {
        const float u = 1.0f - Clamp01(t);
        return 1.0f - u * u * u;
    }

    /// @brief 少し行き過ぎてから戻って止まる（叩きつけるような出方）
    float EaseOutBack(float t)
    {
        constexpr float OVERSHOOT = 1.70158f;
        const float u = Clamp01(t) - 1.0f;
        return 1.0f + (OVERSHOOT + 1.0f) * u * u * u + OVERSHOOT * u * u;
    }

    constexpr float COUNTDOWN_TOTAL_SEC = 3.0f; ///< カウントダウンの長さ（RaceFlowController の COUNTDOWN_SEC と同じ）
    constexpr float GOAL_TOTAL_SEC = 3.0f;      ///< ゴール演出の長さ（タイマーは 3 から 0 へ減る）
}

void GameSceneUI::DrawCountdown(int state, float timer)
{
    // 状態が 1(Countdown) か 2(Go!!) の時以外は確実に描画をスキップする
    if (!m_countdownSprite || (state != 1 && state != 2)) return;

    // 画像は上の段に 3, 2, 1（1マスは幅の 1/3）、下の段に GO!（幅いっぱい）。どちらも高さは半分
    const float cellW = m_countdownSprite->GetWidth() / 3.0f;
    const float cellH = m_countdownSprite->GetHeight() * 0.5f;
    const float baseRot = DirectX::XMConvertToRadians(m_layout.bandRotationDeg);
    const float cx = m_layout.countdownPos.x;
    const float cy = m_layout.countdownPos.y;

    if (state == 1) // Countdown (3, 2, 1)
    {
        // 帯：最初の 0.25 秒で真ん中から横へ開き、そのあとはゆっくり横へ流れる
        const float elapsed = COUNTDOWN_TOTAL_SEC - timer;
        const float open = EaseOutCubic(elapsed / 0.25f);
        const float drift = -30.0f * Clamp01(elapsed / COUNTDOWN_TOTAL_SEC);

        // 数字が変わった瞬間からの時間（0〜1 秒）。変わった瞬間に帯を少し揺らす
        const float sinceTick = 1.0f - (timer - std::floor(timer));
        const float shake = (sinceTick < 0.25f) ? std::sin(sinceTick * 60.0f) * 6.0f * (1.0f - sinceTick / 0.25f) : 0.0f;
        DrawBand(1.0f, open, drift, shake, 1.0f);

        // タイマーの整数部分で描画する数字を切り替える
        const int second = static_cast<int>(timer) + 1;
        const float u = (second == 3) ? 0.0f : (second == 2) ? 0.333f : 0.666f;
        m_countdownSprite->SetUVRect(u, 0.0f, (second == 1) ? 0.334f : 0.333f, 0.5f);

        // 切り取った1マスの中心を原点にして、帯の中心に置く（拡大しても中心から外れない）
        m_countdownSprite->SetOrigin(cellW * 0.5f, cellH * 0.5f);
        m_countdownSprite->SetPos(cx + drift, cy + shake);

        // 残像：叩きつけた瞬間に、大きく広がりながら消える
        if (sinceTick < 0.35f)
        {
            const float k = sinceTick / 0.35f;
            const float echo = m_layout.countdownBaseScale * (1.0f + k * 1.6f);
            m_countdownSprite->SetScale(echo, echo);
            m_countdownSprite->SetRotation(baseRot);
            m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, 0.4f * (1.0f - k));
            m_countdownSprite->Draw();
        }

        // 本体：大きいところから行き過ぎ気味に縮んで止まり、少し傾きを戻す。次の数字の直前に膨らんで消える
        const float in = Clamp01(sinceTick / 0.18f);
        float scale = m_layout.countdownBaseScale * Lerp(1.9f, 1.0f, EaseOutBack(in));
        float alpha = Clamp01(sinceTick / 0.06f);
        if (sinceTick > 0.82f)
        {
            const float k = (sinceTick - 0.82f) / 0.18f;
            scale *= 1.0f + 0.25f * k;
            alpha *= 1.0f - k;
        }
        m_countdownSprite->SetScale(scale, scale);
        m_countdownSprite->SetRotation(baseRot + DirectX::XMConvertToRadians(-10.0f) * (1.0f - EaseOutCubic(in)));
        m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, alpha);
        m_countdownSprite->Draw();
        return;
    }

    // ---- GO!（タイマーは 0 から -1 へ減る） ----
    const float t = Clamp01(-timer);

    // 帯：GO! の後半で上下に縮んで閉じる
    const float squash = (t < 0.6f) ? 1.0f : 1.0f - EaseOutCubic((t - 0.6f) / 0.4f);
    DrawBand(1.0f, 1.0f, -30.0f, 0.0f, squash);

    // 画面全体を一瞬白く光らせる
    DrawFlash(0.45f * (1.0f - Clamp01(t / 0.2f)));

    // GO! も切り取った範囲（下の段）の中心で、帯の中心に置く
    m_countdownSprite->SetUVRect(0.0f, 0.5f, 1.0f, 0.5f);
    m_countdownSprite->SetOrigin(m_countdownSprite->GetWidth() * 0.5f, cellH * 0.5f);
    m_countdownSprite->SetPos(cx + m_layout.goOffset.x, cy + m_layout.goOffset.y);
    m_countdownSprite->SetRotation(baseRot);

    const float goScale = m_layout.countdownBaseScale * 1.2f;
    if (t < 0.35f)
    {
        const float k = t / 0.35f;
        const float echo = goScale * (1.0f + k * 1.4f);
        m_countdownSprite->SetScale(echo, echo);
        m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, 0.45f * (1.0f - k));
        m_countdownSprite->Draw();
    }

    // 大きいところから叩きつけ、後半は手前へ飛んでくるように大きくなりながら消える
    float scale = goScale * Lerp(2.2f, 1.0f, EaseOutBack(t / 0.15f));
    float alpha = Clamp01(t / 0.05f);
    if (t > 0.6f)
    {
        const float k = (t - 0.6f) / 0.4f;
        scale *= 1.0f + 0.6f * EaseOutCubic(k);
        alpha *= 1.0f - k;
    }
    m_countdownSprite->SetScale(scale, scale);
    m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, alpha);
    m_countdownSprite->Draw();
}

void GameSceneUI::DrawGoal(float timer)
{
    if (!m_goalSprite || timer <= 0.0f) return;

    const float t = GOAL_TOTAL_SEC - timer; // ゴールしてからの時間
    const float fade = Clamp01(timer);      // 最後の 1 秒で消える

    // 帯：真ん中から開き、終わりぎわに上下に縮んで閉じる
    const float open = EaseOutCubic(t / 0.3f);
    const float squash = (timer < 0.4f) ? EaseOutCubic(timer / 0.4f) : 1.0f;
    const float drift = 20.0f - 40.0f * Clamp01(t / GOAL_TOTAL_SEC);
    DrawBand(1.0f, open, drift, 0.0f, squash);

    DrawFlash(0.4f * (1.0f - Clamp01(t / 0.25f)));

    // FINISH：右から滑り込んで止まり、そのあとはゆっくり大きくなる
    const float in = Clamp01((t - 0.05f) / 0.45f);
    const float slide = 900.0f * (1.0f - EaseOutCubic(in));
    const float scale = m_layout.goalScale * (1.0f + 0.06f * t);

    // 画像の中心を原点にして、拡大しても FINISH が帯の中心から外れないようにする
    m_goalSprite->SetUVRect(0.0f, 0.0f, 1.0f, 1.0f);
    m_goalSprite->SetOriginCenter();
    m_goalSprite->SetRotation(DirectX::XMConvertToRadians(m_layout.bandRotationDeg));
    m_goalSprite->SetScale(scale, scale);

    const float x = m_layout.goalPos.x + m_layout.goalOffset.x + drift;
    const float y = m_layout.goalPos.y + m_layout.goalOffset.y;

    // 滑り込んでいる間は、後ろに残像を2つ引く
    if (in < 1.0f)
    {
        const float trail = 1.0f - in;
        for (int i = 2; i >= 1; --i)
        {
            m_goalSprite->SetPos(x + slide + 90.0f * i * trail, y);
            m_goalSprite->SetColor(1.0f, 1.0f, 1.0f, 0.22f / i * trail);
            m_goalSprite->Draw();
        }
    }

    m_goalSprite->SetPos(x + slide, y);
    m_goalSprite->SetColor(1.0f, 1.0f, 1.0f, fade);
    m_goalSprite->Draw();
}

void GameSceneUI::DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes)
{
    if (!m_rankingBarSprite || !m_playerUISprite || !m_timeUISprite) return;

    // 後ろのレース画面を暗くして、表を読む画面にする（内部解像度 1280x720 いっぱい）
    if (m_whiteSprite)
    {
        DrawTinted(m_whiteSprite.get(), 0.0f, 0.0f, 1280.0f / 8.0f, 720.0f / 8.0f, 0.0f, 0.0f, 0.0f, m_layout.resultDimAlpha);
    }

    for (int i = 0; i < 4; ++i)
    {
        int playerIndex = finalRanking[i];

        // 誰もゴールしていない/存在しない順位の場合はスキップ
        if (playerIndex < 0) continue;

        // 1位は遅延0秒、2位は0.3秒というように遅らせる
        float delay = i * 0.3f;
        float duration = 0.6f; // 各バーの移動にかかる時間

        // スライドし始めた瞬間にSEを鳴らす
        if (m_rankingAnimTimer >= delay && !m_rankingSePlayed[i])
        {
            if (m_sound) m_sound->Play(SOUND_LABEL::RankingSE);
            m_rankingSePlayed[i] = true;
        }

        // アニメーションの進行割合を算出
        float t = std::clamp((m_rankingAnimTimer - delay) / duration, 0.0f, 1.0f);

        // イージング
        float invT = 1.0f - t;
        t = 1.0f - (invT * invT * invT);

        // 画面右外 から m_layout.resultRankPosへ移動
        float startX = 3000.0f;
        float targetX = m_layout.resultRankPos[i].x;

        float baseX = startX + (targetX - startX) * t;
        float baseY = m_layout.resultRankPos[i].y;

        // バーの描画
        m_rankingBarSprite->SetPos(baseX, baseY);
        m_rankingBarSprite->SetScale(m_layout.resultBarScale, m_layout.resultBarScale);
        m_rankingBarSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        SetRankingBarUV(m_rankingBarSprite.get(), i);
        m_rankingBarSprite->Draw();

        // 〇Pの描画
        float playerX = baseX + m_layout.resultPlayerOffset[i].x;
        float playerY = baseY + m_layout.resultPlayerOffset[i].y;
        m_playerUISprite->SetPos(playerX, playerY);
        m_playerUISprite->SetScale(m_layout.resultPlayerScale[i], m_layout.resultPlayerScale[i]);
        m_playerUISprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        SetPlayerUV(m_playerUISprite.get(), playerIndex);
        m_playerUISprite->Draw();

        // タイムの描画
        float time = finalTimes[i];
        char timeStr[16];

        if (time > 0.0f)
        {
            int minutes = static_cast<int>(time) / 60;
            float seconds = std::fmod(time, 60.0f);
            int centiseconds = static_cast<int>(std::fmod(time, 1.0f) * 100.0f); // 1/100秒

            // 分:秒.1/100秒（例 1:03.64）
            std::snprintf(timeStr, sizeof(timeStr), "%d:%02d.%02d", minutes, static_cast<int>(seconds), centiseconds);
        }
        else
        {
            // タイムが決まらなかった場合はハイフンにする
            std::snprintf(timeStr, sizeof(timeStr), "-:--.--");
        }

        // 名前（自分は YOU、bot は BOT 1 など。ほかの PC の人は P の札だけ）
        const PlayerName& name = m_slotNames[std::clamp(playerIndex, 0, 3)];
        if (playerIndex == m_localSlot || name.isBot)
        {
            constexpr float NAME_S = 0.55f;
            const float nx = baseX + m_layout.resultYouOffset.x;
            const float ny = baseY + m_layout.resultYouOffset.y;
            const UI2Text::Color white{};
            if (playerIndex == m_localSlot)
            {
                m_text.DrawWord(UI2Text::Word::You, nx, ny, NAME_S, white);
            }
            else
            {
                const float w = m_text.DrawWord(UI2Text::Word::Bot, nx, ny, NAME_S, white);
                m_text.DrawNumberInline(std::to_string(name.botNumber), nx + w, ny, NAME_S, white);
            }
        }

        // タイム描画のスタート座標 (ベース座標 ＋ オフセット)
        float timeStartX = baseX + m_layout.resultTimeOffset[i].x;
        float timeStartY = baseY + m_layout.resultTimeOffset[i].y;

        // 完走/未完走描画ループを回す
        for (int c = 0; timeStr[c] != '\0'; ++c)
        {
            // X座標を1文字ずつズラしながら描画
            m_timeUISprite->SetPos(timeStartX + (c * m_layout.resultTimeSpacing[i]), timeStartY);
            m_timeUISprite->SetScale(m_layout.resultTimeScale[i], m_layout.resultTimeScale[i]);
            m_timeUISprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
            SetTimeUV(m_timeUISprite.get(), timeStr[c]);
            m_timeUISprite->Draw();
        }
    }
}

void GameSceneUI::DrawResultSelect(int cursorIndex)
{
    if (!m_selectUISprite || !m_plateSprite) return;

    // 画像は縦に3分割（タイトル・モードセレクト・もう一度）。文字だけの画像なので、下に板を敷く
    const float rowW = m_selectUISprite->GetWidth();
    const float rowH = m_selectUISprite->GetHeight() / 3.0f;
    const float s = m_layout.selectScale;

    // 1段の中心を原点にする（画像全体の中心だと、1段だけ切り出した時に原点が段の外に出てずれる）
    m_selectUISprite->SetOrigin(rowW * 0.5f, rowH * 0.5f);

    for (int i = 0; i < 3; ++i)
    {
        const bool isSelected = (i == cursorIndex);

        // 選んでいる行だけ少し右へ出し、白い板に黒い文字。ほかは黒い板に白い文字
        const float cx = m_layout.selectBasePos.x + (isSelected ? 18.0f : 0.0f);
        const float cy = m_layout.selectBasePos.y + (i - 1) * m_layout.selectSpacing;
        const float plateSX = rowW * s / m_plateSprite->GetWidth();
        const float plateSY = rowH * 0.8f * s / m_plateSprite->GetHeight();
        const float left = cx - rowW * s * 0.5f;
        const float top = cy - rowH * 0.4f * s;

        if (isSelected)
        {
            DrawTinted(m_plateSprite.get(), left, top, plateSX, plateSY, 0.96f, 0.96f, 0.97f, 1.0f);

            // 左に赤い線（板の左の斜めの辺に沿わせる。線の画像は板と同じ傾きなので、板と同じ倍率で描く）
            DrawTinted(m_edgeSprite.get(), left - 18.0f * plateSX, top, plateSX, plateSY, SPEED_HOT.r, SPEED_HOT.g, SPEED_HOT.b, 1.0f);
        }
        else
        {
            DrawTinted(m_plateSprite.get(), left, top, plateSX, plateSY, PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);
        }

        m_selectUISprite->SetUVRect(0.0f, i / 3.0f, 1.0f, 1.0f / 3.0f);
        const Rgb ink = isSelected ? INK_COLOR : Rgb{ 1.0f, 1.0f, 1.0f };
        DrawTinted(m_selectUISprite.get(), cx, cy, s, s, ink.r, ink.g, ink.b, isSelected ? 1.0f : 0.7f);
    }
}

void GameSceneUI::StartCountdownPreview()
{
    m_testCountdownTimer = 2.99f;
    m_isTestPlaying = true;
}

void GameSceneUI::StartGoalPreview()
{
    // ゴール後の余韻である3.0秒からタイマーをスタートさせる
    m_testGoalTimer = 3.0f;
    m_isTestGoalPlaying = true;
}

// ============================================================
// UI2：板・帯・目盛り・順位表
// ============================================================
void GameSceneUI::DrawTinted(Sprite2D* sprite, float x, float y, float sx, float sy, float r, float g, float b, float a)
{
    if (!sprite) return;
    sprite->SetPos(x, y);
    sprite->SetScale(sx, sy);
    sprite->SetColor(r, g, b, a);
    sprite->Draw();
}

void GameSceneUI::DrawLabel(Label label, float x, float y, float r, float g, float b, float a)
{
    if (!m_labelSprite) return;
    m_labelSprite->SetVerticalFrame(static_cast<int>(label), 3);
    DrawTinted(m_labelSprite.get(), x, y, m_layout.labelScale, m_layout.labelScale, r, g, b, a);
}

void GameSceneUI::UpdateStandings(const std::array<StandingRow, 4>& rowsInOrder, int count, int localSlot)
{
    m_standingRows = rowsInOrder;
    m_standingCount = std::clamp(count, 0, 4);
    m_localSlot = localSlot;
}

void GameSceneUI::UpdateItem(bool isVisible, const ItemView& item)
{
    m_isItemVisible = isVisible;
    m_item = item;
}

void GameSceneUI::DrawSpeed()
{
    const float cx = m_layout.meterPos.x;
    const float cy = m_layout.meterPos.y;
    const float meterS = m_layout.meterScale;

    // 1. 文字盤（原点は画像の中心）
    m_meterDialSprite->SetRotation(0.0f);
    DrawTinted(m_meterDialSprite.get(), cx, cy, meterS, meterS, 1.0f, 1.0f, 1.0f, 1.0f);

    // 2. 真ん中の下の数字。いつも3桁分の場所を取り、上の桁の 0 は薄く出す
    //    （桁が増えるたびに数字が横へずれると、走っている間に目で追えないため）
    const bool isRedZone = (m_meterSpeedKmH >= METER_RED_ZONE_KMH);
    const Rgb digitColor = isRedZone ? METER_RED : Rgb{ 1.0f, 1.0f, 1.0f };
    const float digitS = meterS * m_layout.meterDigitScale;
    const float cellW = (m_speedSprite->GetWidth() / 10.0f) * digitS; // 速度の数字は横に10マス
    const float cellH = m_speedSprite->GetHeight() * digitS;
    const float advance = cellW * m_layout.meterDigitAdvance;
    const float digitsW = advance * 2.0f + cellW;
    const float digitsLeft = cx + m_layout.meterDigitOffset.x * meterS - digitsW * 0.5f;
    const float digitsTop = cy + m_layout.meterDigitOffset.y * meterS - cellH * 0.5f;

    const int speed = m_currentSpeedKmH;
    const int digits[3] = { (speed / 100) % 10, (speed / 10) % 10, speed % 10 };
    for (int i = 0; i < 3; ++i)
    {
        const bool isLeadingZero = (i == 0 && speed < 100) || (i == 1 && speed < 10);
        SetSpeedUV(m_speedSprite.get(), digits[i]);
        DrawTinted(m_speedSprite.get(), digitsLeft + i * advance, digitsTop, digitS, digitS,
            digitColor.r, digitColor.g, digitColor.b, isLeadingZero ? 0.15f : 1.0f);
    }

    // 3. 「km/h」（文字盤にあった灰色の字は、数字と重なるので画像から消して、ここで数字の下に描く）
    if (m_labelSprite)
    {
        const float unitS = meterS * m_layout.meterUnitScale;
        const float rowW = m_labelSprite->GetWidth() * unitS;
        const float rowH = (m_labelSprite->GetHeight() / 3.0f) * unitS; // 縦に3つ（LAP / km/h / YOU）の1段
        m_labelSprite->SetVerticalFrame(static_cast<int>(Label::KmH), 3);
        DrawTinted(m_labelSprite.get(),
            cx + m_layout.meterUnitOffset.x * meterS - rowW * 0.5f,
            cy + m_layout.meterUnitOffset.y * meterS - rowH * 0.5f,
            unitS, unitS, 1.0f, 1.0f, 1.0f, 0.6f);
    }

    // 4. 針（いちばん上。0km/h の目盛りから時計回りに回す。画像の針はもともと少し傾いているので、その分を引く）
    const float rate = std::clamp(m_meterSpeedKmH / SPEED_MAX_KMH, 0.0f, 1.0f);
    const float needleDeg = METER_ZERO_DEG + rate * METER_SWEEP_DEG - NEEDLE_IMAGE_DEG;
    m_meterNeedleSprite->SetRotation(DirectX::XMConvertToRadians(needleDeg));
    DrawTinted(m_meterNeedleSprite.get(), cx, cy, meterS, meterS, 1.0f, 1.0f, 1.0f, 1.0f);
}

void GameSceneUI::DrawStandings()
{
    // 1人（ソロ）なら出さない
    if (m_standingCount < 2 || !m_plateSprite || !m_speedSprite || !m_playerUISprite) return;

    for (int i = 0; i < m_standingCount; ++i)
    {
        const StandingRow& row = m_standingRows[i];
        const int slot = std::clamp(row.slot, 0, 3);
        const bool isMe = row.isMe;

        // 下の行ほど少し右へずらして、斜めの流れにする
        const float x = m_layout.standingsPos.x + i * m_layout.standingsRowShift;
        const float y = m_layout.standingsPos.y + i * m_layout.standingsRowSpacing;

        // 自分の行だけ白い板
        if (isMe)
        {
            DrawTinted(m_plateSprite.get(), x, y, m_layout.standingsPlateScale.x, m_layout.standingsPlateScale.y, 0.96f, 0.96f, 0.97f, 1.0f);
        }
        else
        {
            DrawTinted(m_plateSprite.get(), x, y, m_layout.standingsPlateScale.x, m_layout.standingsPlateScale.y,
                PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);
        }

        // 中身はどれも板の縦の真ん中にそろえる（板の高さを変えても、はみ出したりずれたりしない）
        const float centerY = y + m_plateSprite->GetHeight() * m_layout.standingsPlateScale.y * 0.5f;

        // 順位の数字（速度の数字の画像を使い回し、順位の色を掛ける。白い板の上では黒）
        const Rgb c = isMe ? INK_COLOR : RANK_COLORS[i];
        const float digitS = m_layout.standingsDigitScale;
        const float digitH = m_speedSprite->GetHeight() * digitS;
        SetSpeedUV(m_speedSprite.get(), i + 1);
        DrawTinted(m_speedSprite.get(), x + 16.0f, centerY - digitH * 0.5f, digitS, digitS, c.r, c.g, c.b, 1.0f);

        // P の札（1マスは画像の高さの 1/4）
        const float chipS = m_layout.standingsChipScale;
        const float chipX = x + 16.0f + (m_speedSprite->GetWidth() / 10.0f) * digitS + 4.0f; // 数字1マスの右（速度の数字は横に10マス）
        SetPlayerUV(m_playerUISprite.get(), slot);
        DrawTinted(m_playerUISprite.get(), chipX, centerY - m_playerUISprite->GetHeight() * 0.25f * chipS * 0.5f, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);

        const float afterChipX = chipX + m_playerUISprite->GetWidth() * chipS + 8.0f;
        if (isMe)
        {
            m_text.DrawWord(UI2Text::Word::You, afterChipX, centerY - UI2Text::WORD_ROW_HEIGHT * m_layout.standingsTextScale * 1.2f * 0.5f,
                m_layout.standingsTextScale * 1.2f, { INK_COLOR.r, INK_COLOR.g, INK_COLOR.b, 1.0f });
        }
        else
        {
            DrawLinkStats(row, x + m_layout.standingsLinkX, centerY);
        }
    }
}

namespace
{
    // 回線の様子の色：良い（白）・少し悪い（黄）・悪い（赤）。黄と赤は 3P と 1P の色と同じ
    constexpr UI2Text::Color LINK_GOOD = { 1.0f, 1.0f, 1.0f, 0.9f };
    constexpr UI2Text::Color LINK_FAIR = { 0.95f, 0.76f, 0.19f, 1.0f };
    constexpr UI2Text::Color LINK_BAD = { 0.90f, 0.22f, 0.23f, 1.0f };
    constexpr UI2Text::Color LINK_DIM = { 1.0f, 1.0f, 1.0f, 0.8f }; // 薄すぎると後ろのコースに負けて読めない
    constexpr UI2Text::Color OIL_COLOR = { 0.72f, 0.56f, 1.0f, 1.0f }; // オイル（ダッシュの黄・1P の赤と見分けられる紫）

    constexpr float DELAY_FAIR_MS = 100.0f; ///< 遅れがこれを超えたら黄
    constexpr float DELAY_BAD_MS = 200.0f;  ///< 遅れがこれを超えたら赤
    constexpr float LOSS_SHOW_PERCENT = 1.0f;///< ロスがこれ以上の時だけ出す
    constexpr float LOSS_BAD_PERCENT = 10.0f;///< ロスがこれ以上なら赤（未満は黄）
}

void GameSceneUI::DrawLinkStats(const StandingRow& row, float x, float centerY)
{
    const float s = m_layout.standingsTextScale;
    const float digitY = centerY - UI2Text::DIGIT_CELL_HEIGHT * s * 0.5f;                // 数字の上端（縦の真ん中を行にそろえる）
    const float wordY = digitY + (UI2Text::DIGIT_CELL_HEIGHT - UI2Text::WORD_ROW_HEIGHT) * s - 2.0f; // 小さな字を数字の下にそろえる

    // しばらく何も届いていない時は、数字の代わりに「通信なし」
    if (row.isTimeout)
    {
        m_text.DrawWord(UI2Text::Word::NoSignal, x, wordY, s * 1.1f, LINK_BAD);
        return;
    }

    // 遅れ（時計が合うまでは測れないので「--」）
    float cursor = x;
    if (row.link.hasDelay)
    {
        const float delay = row.link.delayMs;
        const UI2Text::Color& c = (delay > DELAY_BAD_MS) ? LINK_BAD : (delay > DELAY_FAIR_MS) ? LINK_FAIR : LINK_GOOD;
        cursor += m_text.DrawNumber(std::to_string(static_cast<int>(std::lround(delay))), cursor, digitY, s, c);
        cursor += m_text.DrawWord(UI2Text::Word::Ms, cursor, wordY, s, LINK_DIM);
    }
    else
    {
        cursor += m_text.DrawNumber("--", cursor, digitY, s, LINK_DIM);
        cursor += m_text.DrawWord(UI2Text::Word::Ms, cursor, wordY, s, LINK_DIM);
    }

    // ロス（落ちている時だけ出す。出ていなければ回線は良い）
    if (row.link.lossPercent >= LOSS_SHOW_PERCENT)
    {
        cursor += 10.0f * s;
        const UI2Text::Color& c = (row.link.lossPercent >= LOSS_BAD_PERCENT) ? LINK_BAD : LINK_FAIR;
        cursor += m_text.DrawWord(UI2Text::Word::Loss, cursor, wordY, s, LINK_DIM);
        cursor += m_text.DrawNumber(std::to_string(static_cast<int>(std::lround(row.link.lossPercent))), cursor, digitY, s, c);
        m_text.DrawWord(UI2Text::Word::Percent, cursor, wordY, s, c);
    }
}

void GameSceneUI::DrawItem()
{
    if (!m_isItemVisible || !m_plateSprite || !m_itemIconSprite) return;

    const float x = m_layout.itemPos.x;
    const float y = m_layout.itemPos.y;
    const float plateH = m_plateSprite->GetHeight() * m_layout.itemPlateScale.y;

    // 「届いた順なら○P、触った時刻で○P の勝ち」（アイテムの板の上に、短い間だけ）
    if (m_itemNotice)
    {
        const float s = m_layout.itemTextScale * 0.8f;
        const float nx = x + m_layout.itemNoticeOffset.x;
        const float ny = y + m_layout.itemNoticeOffset.y;
        const float rowH = UI2Text::WORD_ROW_HEIGHT * s;
        const float chipS = 0.5f;
        const float chipW = (m_playerUISprite->GetWidth() * chipS);
        const float chipH = (m_playerUISprite->GetHeight() / 4.0f) * chipS;

        const float width = 36.0f
            + m_text.GetWordWidth(UI2Text::Word::NoticeArrived, s) + chipW
            + m_text.GetWordWidth(UI2Text::Word::NoticeTouched, s) + chipW
            + m_text.GetWordWidth(UI2Text::Word::NoticeWins, s);
        const float plateH2 = rowH + 14.0f;
        DrawTinted(m_plateSprite.get(), nx, ny, width / m_plateSprite->GetWidth(), plateH2 / m_plateSprite->GetHeight(),
            PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);

        const float ty = ny + 7.0f;
        const float chipY = ny + (plateH2 - chipH) * 0.5f;
        float cursor = nx + 18.0f;
        cursor += m_text.DrawWord(UI2Text::Word::NoticeArrived, cursor, ty, s, {});
        SetPlayerUV(m_playerUISprite.get(), std::clamp(m_itemNotice->firstArrivedSlot - 1, 0, 3));
        DrawTinted(m_playerUISprite.get(), cursor, chipY, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
        cursor += chipW;
        cursor += m_text.DrawWord(UI2Text::Word::NoticeTouched, cursor, ty, s, {});
        SetPlayerUV(m_playerUISprite.get(), std::clamp(m_itemNotice->winnerSlot - 1, 0, 3));
        DrawTinted(m_playerUISprite.get(), cursor, chipY, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
        cursor += chipW;
        m_text.DrawWord(UI2Text::Word::NoticeWins, cursor, ty, s, LINK_FAIR);
    }

    // 「スピン！」「○P がスピン！」（取り合いのお知らせが出ていれば、その上に重ねずに出す）
    if (m_oilNotice)
    {
        const float s = m_layout.itemTextScale * 0.9f;
        const float rowH = UI2Text::WORD_ROW_HEIGHT * s;
        const float plateH2 = rowH + 14.0f;
        const float nx = x + m_layout.itemNoticeOffset.x;
        const float ny = y + m_layout.itemNoticeOffset.y - (m_itemNotice ? plateH2 + 8.0f : 0.0f);
        const bool isMe = (m_oilNotice->victimSlot <= 0);
        const float chipS = 0.5f;
        const float chipW = m_playerUISprite->GetWidth() * chipS;
        const float chipH = (m_playerUISprite->GetHeight() / 4.0f) * chipS;

        const UI2Text::Word word = isMe ? UI2Text::Word::Spin : UI2Text::Word::SpinOther;
        const float width = 36.0f + (isMe ? 0.0f : chipW) + m_text.GetWordWidth(word, s);
        DrawTinted(m_plateSprite.get(), nx, ny, width / m_plateSprite->GetWidth(), plateH2 / m_plateSprite->GetHeight(),
            PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);

        float cursor = nx + 18.0f;
        if (!isMe)
        {
            // 自分のオイルで、ほかの人が滑った
            SetPlayerUV(m_playerUISprite.get(), std::clamp(m_oilNotice->victimSlot - 1, 0, 3));
            DrawTinted(m_playerUISprite.get(), cursor, ny + (plateH2 - chipH) * 0.5f, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
            cursor += chipW;
        }
        m_text.DrawWord(word, cursor, ny + 7.0f, s, isMe ? LINK_BAD : OIL_COLOR);
    }

    // 黒い板
    DrawTinted(m_plateSprite.get(), x, y, m_layout.itemPlateScale.x, m_layout.itemPlateScale.y,
        PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);

    // 何を出すか（ダッシュ中は持ち物より優先）
    enum Icon { None = 0, Question = 1, Dash = 2, Oil = 3 };
    Icon icon = Question;
    UI2Text::Word title = UI2Text::Word::ItemNone;
    std::optional<UI2Text::Word> sub;
    UI2Text::Color titleColor{};
    UI2Text::Color iconColor = { 1.0f, 1.0f, 1.0f, 0.3f };
    bool showGauge = false;

    if (m_item.isBoosting)
    {
        icon = Dash; title = UI2Text::Word::ItemBoosting; titleColor = LINK_FAIR; iconColor = LINK_FAIR;
    }
    else
    {
        switch (m_item.state)
        {
        case ItemSlotState::Empty:
            // 説明（「箱に触れると取れる」）は出さない。名前だけ
            break;
        case ItemSlotState::Picking:
            // 結果が早く届いても、ゲージは決まった時間だけ見せる（回線の速さが見た目に出ないように）
            title = UI2Text::Word::ItemPicking; iconColor = { 1.0f, 1.0f, 1.0f, 0.6f }; showGauge = true;
            break;
        case ItemSlotState::Holding:
            if (m_item.kind == ItemKind::Oil)
            {
                icon = Oil; title = UI2Text::Word::ItemOil; sub = UI2Text::Word::ItemUse; titleColor = OIL_COLOR; iconColor = OIL_COLOR;
            }
            else
            {
                icon = Dash; title = UI2Text::Word::ItemDash; sub = UI2Text::Word::ItemUse; titleColor = LINK_FAIR; iconColor = LINK_FAIR;
            }
            break;
        case ItemSlotState::Lost:
            title = UI2Text::Word::ItemLost; titleColor = LINK_BAD; iconColor = LINK_BAD;
            break;
        }
    }

    // 斜めの枠と、中の印（枠・？・ダッシュは横に並んだ 1マスずつ）
    const float cell = m_itemIconSprite->GetHeight();
    const float iconS = m_layout.itemIconScale;
    const float iconX = x + 22.0f;
    const float iconY = y + (plateH - cell * iconS) * 0.5f;
    m_itemIconSprite->SetSourceRect(0, 0, static_cast<long>(cell), static_cast<long>(cell));
    DrawTinted(m_itemIconSprite.get(), iconX, iconY, iconS, iconS, 1.0f, 1.0f, 1.0f, 0.35f);
    if (icon != None)
    {
        m_itemIconSprite->SetSourceRect(static_cast<long>(cell * static_cast<float>(icon)), 0, static_cast<long>(cell), static_cast<long>(cell));
        DrawTinted(m_itemIconSprite.get(), iconX, iconY, iconS, iconS, iconColor.r, iconColor.g, iconColor.b, iconColor.a);
    }

    // 名前と、その下の小さな説明（またはゲージ）
    const float s = m_layout.itemTextScale;
    const float textX = iconX + cell * iconS + 18.0f;
    const bool hasSecondLine = sub.has_value() || showGauge;
    const float titleY = hasSecondLine ? y + plateH * 0.5f - UI2Text::WORD_ROW_HEIGHT * s : y + (plateH - UI2Text::WORD_ROW_HEIGHT * s) * 0.5f;
    m_text.DrawWord(title, textX, titleY, s, titleColor);

    const float secondY = y + plateH * 0.5f + 2.0f;
    if (sub)
    {
        m_text.DrawWord(*sub, textX, secondY, s * 0.8f, LINK_DIM);
    }
    if (showGauge && m_whiteSprite)
    {
        // 白い四角（8x8）を伸ばしてゲージにする
        const float gaugeW = 170.0f;
        const float gaugeH = 10.0f;
        const float gy = secondY + 8.0f;
        const float px = 1.0f / m_whiteSprite->GetWidth();
        DrawTinted(m_whiteSprite.get(), textX, gy, gaugeW * px, gaugeH * px, 1.0f, 1.0f, 1.0f, 0.18f);
        const float rate = std::clamp(m_item.pickupRate, 0.0f, 1.0f);
        DrawTinted(m_whiteSprite.get(), textX, gy, gaugeW * rate * px, gaugeH * px, LINK_FAIR.r, LINK_FAIR.g, LINK_FAIR.b, 1.0f);
    }
}

void GameSceneUI::DrawBand(float alpha, float openRate, float offsetX, float offsetY, float squash)
{
    if (!m_bandSprite || alpha <= 0.0f || openRate <= 0.0f || squash <= 0.0f) return;

    // 原点は画像の中心（Init で SetOriginCenter）。中心の位置で傾け、中心から横（openRate）と縦（squash）に伸び縮みさせる
    m_bandSprite->SetRotation(DirectX::XMConvertToRadians(m_layout.bandRotationDeg));
    DrawTinted(m_bandSprite.get(), m_layout.bandPos.x + offsetX, m_layout.bandPos.y + offsetY,
        m_layout.bandScale.x * openRate, m_layout.bandScale.y * squash, 1.0f, 1.0f, 1.0f, alpha);
}

void GameSceneUI::DrawFlash(float alpha)
{
    if (!m_whiteSprite || alpha <= 0.0f) return;

    // 白い四角（8x8）を内部解像度いっぱいに伸ばす
    DrawTinted(m_whiteSprite.get(), 0.0f, 0.0f, 1280.0f / m_whiteSprite->GetWidth(), 720.0f / m_whiteSprite->GetHeight(), 1.0f, 1.0f, 1.0f, alpha);
}

void GameSceneUI::ToggleRankingPreview()
{
    m_isTestRankingPlaying = !m_isTestRankingPlaying;
    if (m_isTestRankingPlaying)
    {
        m_rankingAnimTimer = 0.0f;
        m_rankingSePlayed.fill(false); // プレビューのたびにSEも最初から鳴らす
    }
}
void GameSceneUI::DrawCompare()
{
    if (!m_compare.isVisible || !m_plateSprite) return;

    // 1行目：今の方式。左から手当てが少ない順（1〜4 のキーと同じ並び）
    UI2Text::Word modeWord = UI2Text::Word::PredictPhysics;
    switch (m_compare.mode)
    {
    case RemotePrediction::Mode::None:      modeWord = UI2Text::Word::PredictNone; break;
    case RemotePrediction::Mode::Linear:    modeWord = UI2Text::Word::PredictLinear; break;
    case RemotePrediction::Mode::ArcCourse: modeWord = UI2Text::Word::PredictArc; break;
    case RemotePrediction::Mode::Physics:   modeWord = UI2Text::Word::PredictPhysics; break;
    }

    // 2行目：本当の位置とのずれ（車の何台分か）。1台分を超えると、ぶつかったかどうかが2人の画面で食い違う
    constexpr float GAP_FAIR_CARS = 0.3f; ///< これ以上なら黄
    constexpr float GAP_BAD_CARS = 1.0f;  ///< これ以上なら赤
    char gapText[16] = "--";
    UI2Text::Color gapColor = LINK_DIM;
    if (m_compare.hasGap)
    {
        std::snprintf(gapText, sizeof(gapText), "%.1f", m_compare.gapCars);
        gapColor = (m_compare.gapCars >= GAP_BAD_CARS) ? LINK_BAD : (m_compare.gapCars >= GAP_FAIR_CARS) ? LINK_FAIR : LINK_GOOD;
    }

    const float s1 = m_layout.compareScale;
    const float s2 = s1 * 0.8f;
    const float s3 = s1 * 0.6f;
    constexpr float NUMBER_RATIO = 0.75f; // 数字は少し大きめにして、まずそこに目が行くようにする
    constexpr float GAP_SPACE = 8.0f;

    const float line1W = m_text.GetWordWidth(modeWord, s1);
    const float line2W = m_text.GetWordWidth(UI2Text::Word::TrueGap, s2) + GAP_SPACE
        + m_text.GetNumberInlineWidth(gapText, s2, NUMBER_RATIO)
        + m_text.GetWordWidth(UI2Text::Word::CarLengths, s2);
    const float line3W = m_text.GetWordWidth(UI2Text::Word::TrueCarHint, s3);

    const float row1H = UI2Text::WORD_ROW_HEIGHT * s1;
    const float row2H = UI2Text::WORD_ROW_HEIGHT * s2;
    const float row3H = UI2Text::WORD_ROW_HEIGHT * s3;
    constexpr float PADDING_X = 40.0f; // 板の両端は斜めなので、文字が角にかからないように広めに空ける
    constexpr float PADDING_Y = 6.0f;

    const float plateW = (std::max)({ line1W, line2W, line3W }) + PADDING_X * 2.0f;
    const float plateH = row1H + row2H + row3H + PADDING_Y * 2.0f;
    const float left = m_layout.comparePos.x - plateW * 0.5f;
    const float top = m_layout.comparePos.y;

    DrawTinted(m_plateSprite.get(), left, top, plateW / m_plateSprite->GetWidth(), plateH / m_plateSprite->GetHeight(),
        PLATE_COLOR.r, PLATE_COLOR.g, PLATE_COLOR.b, m_layout.plateAlpha);

    // どの行も真ん中にそろえる
    const float centerX = m_layout.comparePos.x;
    float y = top + PADDING_Y;
    m_text.DrawWord(modeWord, centerX - line1W * 0.5f, y, s1, {});
    y += row1H;

    float cursor = centerX - line2W * 0.5f;
    cursor += m_text.DrawWord(UI2Text::Word::TrueGap, cursor, y, s2, LINK_DIM);
    cursor += GAP_SPACE;
    cursor += m_text.DrawNumberInline(gapText, cursor, y, s2, gapColor, NUMBER_RATIO);
    m_text.DrawWord(UI2Text::Word::CarLengths, cursor, y, s2, LINK_DIM);
    y += row2H;

    m_text.DrawWord(UI2Text::Word::TrueCarHint, centerX - line3W * 0.5f, y, s3, LINK_DIM);
}
