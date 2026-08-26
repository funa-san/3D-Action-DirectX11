#include "GameSceneUI.h"
#include "Sound.h"

#include <algorithm> 
#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

void GameSceneUI::Init(ID3D11Device* device)
{
    // JSONから前回の設定座標とスケールをロード
    LoadConfig();

    // スピードメーターUIの初期化
    m_speedSprite = std::make_unique<Sprite2D>();
    m_speedSprite->Load(device, "Asset/Texture/Speedometer1.png");

    // ラップカウンターUIの初期化
    m_lapSprite = std::make_unique<Sprite2D>();
    m_lapSprite->Load(device, "Asset/Texture/Lapcount.png");

    // ランキングUIの初期化
    m_rankSprite = std::make_unique<Sprite2D>();
    m_rankSprite->Load(device, "Asset/Texture/Ranking.png");

    // カウントダウンUIの初期化
    m_countdownSprite = std::make_unique<Sprite2D>();
    m_countdownSprite->Load(device, "Asset/Texture/Countdown.png");

	// ゴールUIの初期化
    m_goalSprite = std::make_unique<Sprite2D>();
    m_goalSprite->Load(device, "Asset/Texture/Goal.png");

    // ランキングUIの初期化
    m_playerUISprite = std::make_unique<Sprite2D>();
    m_playerUISprite->Load(device, "Asset/Texture/PlayerUI.png");

    m_rankingBarSprite = std::make_unique<Sprite2D>();
    m_rankingBarSprite->Load(device, "Asset/Texture/RankingberUI.png");

    m_timeUISprite = std::make_unique<Sprite2D>();
    m_timeUISprite->Load(device, "Asset/Texture/TimeUI.png");

    m_selectUISprite = std::make_unique<Sprite2D>();
    m_selectUISprite->Load(device, "Asset/Texture/SelectUI.png");
    m_selectUISprite->SetOriginCenter();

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
}

void GameSceneUI::UpdateSpeed(int speedKmH)
{
    m_currentSpeedKmH = std::clamp(speedKmH, 0, 220);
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

    // ランキング画面に入った瞬間にタイマーを0にリセットする
    if (isRanking && !m_wasRanking)
    {
        m_rankingAnimTimer = 0.0f;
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

    // 横6列、縦2行 (1枠の幅1/6、高さ1/2)
    const float w = 1.0f / 6.0f;
    const float h = 1.0f / 2.0f;

    int col = 0;
    int row = 0;

    if (character >= '1' && character <= '6')
    {
        col = character - '1';
        row = 0;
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
    // スピードメーターはカウントダウン(1)～レース中(3)のみ表示
    bool showSpeed = (state >= 1 && state <= 3);

    // ラップと順位はカウントダウン(1)～ゴール直後(4)まで表示
    bool showRankAndLap = (state >= 1 && state <= 4);

    // --- スピードメーターの描画 ---
    if (m_speedSprite && showSpeed)
    {
        m_speedSprite->SetScale(m_speedScale, m_speedScale);
        m_speedSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        int digits[3];
        digits[0] = (m_currentSpeedKmH / 100) % 10;
        digits[1] = (m_currentSpeedKmH / 10) % 10;
        digits[2] = m_currentSpeedKmH % 10;

        // 同じ画像を3回、位置とUVを変えながら使い回して描画する
        for (int i = 0; i < 3; ++i)
        {
            m_speedSprite->SetPos(m_speedPos.x + (i * m_speedSpacing), m_speedPos.y);
            SetSpeedUV(m_speedSprite.get(), digits[i]);
            m_speedSprite->Draw();
        }
    }

    // --- ラップカウンターの描画 ---
    if (m_lapSprite && showRankAndLap)
    {
        m_lapSprite->SetScale(m_lapScale, m_lapScale);
        m_lapSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        // 現在のラップの描画
        m_lapSprite->SetPos(m_lapPos.x, m_lapPos.y);
        SetLapUV(m_lapSprite.get(), m_currentLap - 1);
        m_lapSprite->Draw();

        // スラッシュ 「/」 の描画
        m_lapSprite->SetPos(
            m_lapPos.x + (m_lapSlashOffset.x * m_lapScale),
            m_lapPos.y + (m_lapSlashOffset.y * m_lapScale)
        );
        SetLapUV(m_lapSprite.get(), 3);
        m_lapSprite->Draw();

        // 最大ラップ 「3」 の描画
        m_lapSprite->SetPos(
            m_lapPos.x + (m_lapMaxOffset.x * m_lapScale),
            m_lapPos.y + (m_lapMaxOffset.y * m_lapScale)
        );
        SetLapUV(m_lapSprite.get(), 2);
        m_lapSprite->Draw();
    }

    // 順位の描画
    if (m_rankSprite && showRankAndLap)
    {
        m_rankSprite->SetScale(m_rankScale, m_rankScale);
        m_rankSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        m_rankSprite->SetPos(m_rankPos.x, m_rankPos.y);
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

void GameSceneUI::DrawCountdown(int state, float timer)
{
    // 状態が 1(Countdown) か 2(Go!!) の時以外は確実に描画をスキップする
    if (!m_countdownSprite || (state != 1 && state != 2)) return;

    // 画面中央に配置
    m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

    // 小数部分を使ったポップアップアニメーション
    float fraction = timer - std::floor(timer);
    float animScale = m_countdownBaseScale * (1.0f + (fraction * 0.5f));

    if (state == 1) // Countdown (3, 2, 1)
    {
        m_countdownSprite->SetPos(m_countdownPos.x, m_countdownPos.y);
        m_countdownSprite->SetScale(animScale, animScale);

        // タイマーの整数部分で描画する数字を切り替える
        int second = static_cast<int>(timer) + 1;
        if (second == 3) m_countdownSprite->SetUVRect(0.0f, 0.0f, 0.333f, 0.5f);
        else if (second == 2) m_countdownSprite->SetUVRect(0.333f, 0.0f, 0.333f, 0.5f);
        else if (second == 1) m_countdownSprite->SetUVRect(0.666f, 0.0f, 0.334f, 0.5f);
    }
    else if (state == 2) // Go!!
    {
        m_countdownSprite->SetPos(m_countdownPos.x - m_goOffset.x, m_countdownPos.y - m_goOffset.y);

        // GO!! は大きめに表示し、フェードアウトして消えるようにする
        float alpha = std::clamp(timer + 1.0f, 0.0f, 1.0f);
        m_countdownSprite->SetColor(1.0f, 1.0f, 1.0f, alpha);

        float goScale = m_countdownBaseScale * 1.2f;
        m_countdownSprite->SetScale(goScale, goScale);
        m_countdownSprite->SetUVRect(0.0f, 0.5f, 1.0f, 0.5f);
    }

    m_countdownSprite->Draw();
}

void GameSceneUI::DrawGoal(float timer)
{
    if (!m_goalSprite || timer <= 0.0f) return;

    // フェードアウト
    float alpha = std::clamp(timer, 0.0f, 1.0f);

    // ズームイン
    float currentScale = m_goalScale + (3.0f - timer) * 0.1f;

    m_goalSprite->SetPos(m_goalPos.x - m_goalOffset.x, m_goalPos.y - m_goalOffset.y);
    m_goalSprite->SetScale(currentScale, currentScale);
    m_goalSprite->SetColor(1.0f, 1.0f, 1.0f, alpha);

    // UVRectは画像全体を使うためリセットしておく
    m_goalSprite->SetUVRect(0.0f, 0.0f, 1.0f, 1.0f);

    m_goalSprite->Draw();
}

void GameSceneUI::DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes)
{
    if (!m_rankingBarSprite || !m_playerUISprite || !m_timeUISprite) return;

    // ↓各順位のSEが鳴ったかどうかを記録する配列
    static bool hasPlayedSE[4] = { false, false, false, false };

    // ランキングアニメーションタイマーがリセットされたら、SE再生フラグもリセット
    if (m_rankingAnimTimer == 0.0f)
    {
        for (int i = 0; i < 4; ++i) hasPlayedSE[i] = false;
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
        if (m_rankingAnimTimer >= delay && !hasPlayedSE[i])
        {
            Sound::Instance().Play(SOUND_LABEL::RankingSE);
            hasPlayedSE[i] = true;
        }

        // アニメーションの進行割合を算出
        float t = std::clamp((m_rankingAnimTimer - delay) / duration, 0.0f, 1.0f);

        // イージング 
        float invT = 1.0f - t;
        t = 1.0f - (invT * invT * invT);

        // 画面右外 から m_resultRankPosへ移動
        float startX = 3000.0f;
        float targetX = m_resultRankPos[i].x;

        float baseX = startX + (targetX - startX) * t;
        float baseY = m_resultRankPos[i].y;

        // バーの描画
        m_rankingBarSprite->SetPos(baseX, baseY);
        m_rankingBarSprite->SetScale(m_resultBarScale, m_resultBarScale);
        m_rankingBarSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        SetRankingBarUV(m_rankingBarSprite.get(), i);
        m_rankingBarSprite->Draw();

        // 〇Pの描画
        float playerX = baseX + m_resultPlayerOffset[i].x;
        float playerY = baseY + m_resultPlayerOffset[i].y;
        m_playerUISprite->SetPos(playerX, playerY);
        m_playerUISprite->SetScale(m_resultPlayerScale[i], m_resultPlayerScale[i]);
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
            int ms = static_cast<int>(std::fmod(time, 1.0f) * 100.0f);

            std::snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d", minutes, static_cast<int>(seconds), ms);
        }
        else
        {
            // タイムが決まらなかった場合はハイフンにする
            std::snprintf(timeStr, sizeof(timeStr), "--:--:--");
        }

        // タイム描画のスタート座標 (ベース座標 ＋ オフセット)
        float timeStartX = baseX + m_resultTimeOffset[i].x;
        float timeStartY = baseY + m_resultTimeOffset[i].y;

        // 完走/未完走描画ループを回す
        for (int c = 0; timeStr[c] != '\0'; ++c)
        {
            // X座標を1文字ずつズラしながら描画
            m_timeUISprite->SetPos(timeStartX + (c * m_resultTimeSpacing[i]), timeStartY);
            m_timeUISprite->SetScale(m_resultTimeScale[i], m_resultTimeScale[i]);
            m_timeUISprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
            SetTimeUV(m_timeUISprite.get(), timeStr[c]);
            m_timeUISprite->Draw();
        }
    }
}

void GameSceneUI::DrawResultSelect(int cursorIndex)
{
    if (!m_selectUISprite) return;

    // 画像は縦に3分割されているため、ループで回してUVをずらす
    for (int i = 0; i < 3; ++i)
    {
        // 基準座標から上下にずらして配置する
        float posY = m_selectBasePos.y + (i - 1) * m_selectSpacing;

        m_selectUISprite->SetPos(m_selectBasePos.x, posY);
        m_selectUISprite->SetScale(m_selectScale, m_selectScale);

        // UV設定 (高さを 1/3 ずつ切り取る)
        float vTop = i * (1.0f / 3.0f);
        m_selectUISprite->SetUVRect(0.0f, vTop, 1.0f, (1.0f / 3.0f));

        // 選択されているインデックスだけ不透明、それ以外は半透明にする
        if (i == cursorIndex) {
            m_selectUISprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f); // 選択中
        }
        else {
            m_selectUISprite->SetColor(0.5f, 0.5f, 0.5f, 0.5f); // 選択外(半透明)
        }

        m_selectUISprite->Draw();
    }
}

// ========================================================
// ImGui 描画と JSONセーブ＆ロード
// ========================================================
void GameSceneUI::DrawImGui()
{
#ifdef _DEBUG
    ImGui::Begin("GameScene UI Setup");

    bool changed = false; // 値が変更されたかを検知するフラグ

    if (ImGui::CollapsingHeader("Lap Counter UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Lap Base Pos", &m_lapPos.x, 1.0f);
        ImGui::DragFloat("Lap Scale", &m_lapScale, 0.01f);
        ImGui::DragFloat2("Lap Slash (/) Offset", &m_lapSlashOffset.x, 1.0f);
        ImGui::DragFloat2("Lap Max (3) Offset", &m_lapMaxOffset.x, 1.0f);
    }

    if (ImGui::CollapsingHeader("Speedometer UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Speed Pos", &m_speedPos.x, 1.0f);
        ImGui::DragFloat("Speed Scale", &m_speedScale, 0.01f);
        ImGui::DragFloat("Speed Spacing", &m_speedSpacing, 1.0f);
    }

    if (ImGui::CollapsingHeader("Ranking UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Rank Pos", &m_rankPos.x, 1.0f);
        ImGui::DragFloat("Rank Scale", &m_rankScale, 0.01f);
    }

    if (ImGui::CollapsingHeader("Countdown UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Countdown Pos", &m_countdownPos.x, 1.0f);
        ImGui::DragFloat("Countdown Scale", &m_countdownBaseScale, 0.01f);

        ImGui::DragFloat2("Go!! Offset (Center Fix)", &m_goOffset.x, 1.0f);

        // ボタンを押すとタイマーがリセットされてUIのプレビュー再生が始まる
        if (ImGui::Button("Replay UI Animation", ImVec2(200, 30)))
        {
            m_testCountdownTimer = 2.99f;
            m_isTestPlaying = true;
        }
    }

    if (ImGui::CollapsingHeader("Goal UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Goal Pos", &m_goalPos.x, 1.0f);
        ImGui::DragFloat("Goal Scale", &m_goalScale, 0.01f);
        ImGui::DragFloat2("Goal Offset (Center Fix)", &m_goalOffset.x, 1.0f);

        if (ImGui::Button("Test Goal Animation", ImVec2(200, 30)))
        {
            // ゴール後の余韻である3.0秒からタイマーをスタートさせる
            m_testGoalTimer = 3.0f;
            m_isTestGoalPlaying = true;
        }
    }

    if (ImGui::CollapsingHeader("Result Ranking UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        // テスト表示の切り替えボタン
        if (ImGui::Button(m_isTestRankingPlaying ? "Stop Ranking Preview" : "Start Ranking Preview", ImVec2(200, 30)))
        {
            m_isTestRankingPlaying = !m_isTestRankingPlaying;
            if (m_isTestRankingPlaying) {
                m_rankingAnimTimer = 0.0f;
            }
        }
        ImGui::Spacing();

        ImGui::Text("1. Background Bar");
        ImGui::DragFloat2("1st Place Pos", &m_resultRankPos[0].x, 1.0f);
        ImGui::DragFloat2("2nd Place Pos", &m_resultRankPos[1].x, 1.0f);
        ImGui::DragFloat2("3rd Place Pos", &m_resultRankPos[2].x, 1.0f);
        ImGui::DragFloat2("4th Place Pos", &m_resultRankPos[3].x, 1.0f);
        ImGui::DragFloat("Bar Scale", &m_resultBarScale, 0.01f);

        ImGui::Separator();
        for (int i = 0; i < 4; ++i)
        {
            std::string label = "Rank " + std::to_string(i + 1) + " Settings";
            if (ImGui::TreeNode(label.c_str()))
            {
                ImGui::Text("Player Icon");
                ImGui::DragFloat2("Icon Offset", &m_resultPlayerOffset[i].x, 1.0f);
                ImGui::DragFloat("Icon Scale", &m_resultPlayerScale[i], 0.01f);

                ImGui::Text("Time Text");
                ImGui::DragFloat2("Time Offset", &m_resultTimeOffset[i].x, 1.0f);
                ImGui::DragFloat("Time Scale", &m_resultTimeScale[i], 0.01f);
                ImGui::DragFloat("Time Spacing", &m_resultTimeSpacing[i], 0.5f);

                ImGui::TreePop();
            }
        }
    }

    if (ImGui::CollapsingHeader("Result Select UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Base Pos", &m_selectBasePos.x, 1.0f);
        ImGui::DragFloat("Spacing", &m_selectSpacing, 1.0f);
        ImGui::DragFloat("Scale", &m_selectScale, 0.01f);
    }

    ImGui::Separator();
    if (ImGui::Button("Save Config to JSON", ImVec2(200, 30)))
    {
        SaveConfig();
    }

    ImGui::End();
#endif
}

void GameSceneUI::SaveConfig()
{
    json j;
    j["lap"]["posX"] = m_lapPos.x;
    j["lap"]["posY"] = m_lapPos.y;
    j["lap"]["scale"] = m_lapScale;
    j["lap"]["slashOffsetX"] = m_lapSlashOffset.x;
    j["lap"]["slashOffsetY"] = m_lapSlashOffset.y;
    j["lap"]["maxOffsetX"] = m_lapMaxOffset.x;
    j["lap"]["maxOffsetY"] = m_lapMaxOffset.y;

    j["speed"]["posX"] = m_speedPos.x;
    j["speed"]["posY"] = m_speedPos.y;
    j["speed"]["scale"] = m_speedScale;
    j["speed"]["spacing"] = m_speedSpacing;

    j["rank"]["posX"] = m_rankPos.x;
    j["rank"]["posY"] = m_rankPos.y;
    j["rank"]["scale"] = m_rankScale;

    j["countdown"]["posX"] = m_countdownPos.x;
    j["countdown"]["posY"] = m_countdownPos.y;
    j["countdown"]["scale"] = m_countdownBaseScale;
    j["countdown"]["goOffsetX"] = m_goOffset.x;
    j["countdown"]["goOffsetY"] = m_goOffset.y;

    j["goal"]["posX"] = m_goalPos.x;
    j["goal"]["posY"] = m_goalPos.y;
    j["goal"]["scale"] = m_goalScale;
    j["goal"]["offsetX"] = m_goalOffset.x;
    j["goal"]["offsetY"] = m_goalOffset.y;

    for (int i = 0; i < 4; ++i) {
        std::string suffix = std::to_string(i + 1); // 1, 2, 3, 4

        j["result"]["posX" + suffix] = m_resultRankPos[i].x;
        j["result"]["posY" + suffix] = m_resultRankPos[i].y;

        j["result"]["playerOffsetX" + suffix] = m_resultPlayerOffset[i].x;
        j["result"]["playerOffsetY" + suffix] = m_resultPlayerOffset[i].y;
        j["result"]["playerScale" + suffix] = m_resultPlayerScale[i];

        j["result"]["timeOffsetX" + suffix] = m_resultTimeOffset[i].x;
        j["result"]["timeOffsetY" + suffix] = m_resultTimeOffset[i].y;
        j["result"]["timeScale" + suffix] = m_resultTimeScale[i];
        j["result"]["timeSpacing" + suffix] = m_resultTimeSpacing[i];
    }
    j["result"]["barScale"] = m_resultBarScale;

    j["resultSelect"]["posX"] = m_selectBasePos.x;
    j["resultSelect"]["posY"] = m_selectBasePos.y;
    j["resultSelect"]["spacing"] = m_selectSpacing;
    j["resultSelect"]["scale"] = m_selectScale;

    std::ofstream file(m_uiConfigPath);
    if (file.is_open()) file << std::setw(4) << j << std::endl;
}

void GameSceneUI::LoadConfig()
{
    std::ifstream file(m_uiConfigPath);
    if (!file.is_open()) return;

    json j;
    try { file >> j; }
    catch (...) { return; }

    if (j.contains("lap"))
    {
        m_lapPos.x = j["lap"].value("posX", m_lapPos.x);
        m_lapPos.y = j["lap"].value("posY", m_lapPos.y);
        m_lapScale = j["lap"].value("scale", m_lapScale);
        m_lapSlashOffset.x = j["lap"].value("slashOffsetX", m_lapSlashOffset.x);
        m_lapSlashOffset.y = j["lap"].value("slashOffsetY", m_lapSlashOffset.y);
        m_lapMaxOffset.x = j["lap"].value("maxOffsetX", m_lapMaxOffset.x);
        m_lapMaxOffset.y = j["lap"].value("maxOffsetY", m_lapMaxOffset.y);
    }

    if (j.contains("speed"))
    {
        m_speedPos.x = j["speed"].value("posX", m_speedPos.x);
        m_speedPos.y = j["speed"].value("posY", m_speedPos.y);
        m_speedScale = j["speed"].value("scale", m_speedScale);
        m_speedSpacing = j["speed"].value("spacing", m_speedSpacing);
    }

    if (j.contains("rank"))
    {
        m_rankPos.x = j["rank"].value("posX", m_rankPos.x);
        m_rankPos.y = j["rank"].value("posY", m_rankPos.y);
        m_rankScale = j["rank"].value("scale", m_rankScale);
    }

    if (j.contains("countdown"))
    {
        m_countdownPos.x = j["countdown"].value("posX", m_countdownPos.x);
        m_countdownPos.y = j["countdown"].value("posY", m_countdownPos.y);
        m_countdownBaseScale = j["countdown"].value("scale", m_countdownBaseScale);
        m_goOffset.x = j["countdown"].value("goOffsetX", m_goOffset.x);
        m_goOffset.y = j["countdown"].value("goOffsetY", m_goOffset.y);
    }

    if (j.contains("goal")) {
        m_goalPos.x = j["goal"].value("posX", m_goalPos.x);
        m_goalPos.y = j["goal"].value("posY", m_goalPos.y);
        m_goalScale = j["goal"].value("scale", m_goalScale);
        m_goalOffset.x = j["goal"].value("offsetX", m_goalOffset.x);
        m_goalOffset.y = j["goal"].value("offsetY", m_goalOffset.y);
    }

    if (j.contains("result"))
    {
        for (int i = 0; i < 4; ++i) {
            std::string suffix = std::to_string(i + 1);

            m_resultRankPos[i].x = j["result"].value("posX" + suffix, m_resultRankPos[i].x);
            m_resultRankPos[i].y = j["result"].value("posY" + suffix, m_resultRankPos[i].y);

            m_resultPlayerOffset[i].x = j["result"].value("playerOffsetX" + suffix, m_resultPlayerOffset[i].x);
            m_resultPlayerOffset[i].y = j["result"].value("playerOffsetY" + suffix, m_resultPlayerOffset[i].y);
            m_resultPlayerScale[i] = j["result"].value("playerScale" + suffix, m_resultPlayerScale[i]);

            m_resultTimeOffset[i].x = j["result"].value("timeOffsetX" + suffix, m_resultTimeOffset[i].x);
            m_resultTimeOffset[i].y = j["result"].value("timeOffsetY" + suffix, m_resultTimeOffset[i].y);
            m_resultTimeScale[i] = j["result"].value("timeScale" + suffix, m_resultTimeScale[i]);
            m_resultTimeSpacing[i] = j["result"].value("timeSpacing" + suffix, m_resultTimeSpacing[i]);
        }
        m_resultBarScale = j["result"].value("barScale", m_resultBarScale);
    }

    if (j.contains("resultSelect"))
    {
        m_selectBasePos.x = j["resultSelect"].value("posX", m_selectBasePos.x);
        m_selectBasePos.y = j["resultSelect"].value("posY", m_selectBasePos.y);
        m_selectSpacing = j["resultSelect"].value("spacing", m_selectSpacing);
        m_selectScale = j["resultSelect"].value("scale", m_selectScale);
    }
}