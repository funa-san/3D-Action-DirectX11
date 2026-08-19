#include "GameSceneUI.h"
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

void GameSceneUI::Draw()
{
    // --- スピードメーターの描画 ---
    if (m_speedSprite)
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
    if (m_lapSprite)
    {
        m_lapSprite->SetScale(m_lapScale, m_lapScale);
        m_lapSprite->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        // 現在のラップの描画
        m_lapSprite->SetPos(m_lapPos.x, m_lapPos.y);
        SetLapUV(m_lapSprite.get(), m_currentLap - 1); // 1なら0, 2なら1, 3なら2
        m_lapSprite->Draw();

        // スラッシュ 「/」 の描画
        m_lapSprite->SetPos(
            m_lapPos.x + (m_lapSlashOffset.x * m_lapScale),
            m_lapPos.y + (m_lapSlashOffset.y * m_lapScale)
        );
        SetLapUV(m_lapSprite.get(), 3); // インデックス3が「/」
        m_lapSprite->Draw();

        // 最大ラップ 「3」 の描画
        m_lapSprite->SetPos(
            m_lapPos.x + (m_lapMaxOffset.x * m_lapScale),
            m_lapPos.y + (m_lapMaxOffset.y * m_lapScale)
        );
        SetLapUV(m_lapSprite.get(), 2); // インデックス2が「3」
        m_lapSprite->Draw();
    }

    // 順位の描画
    if (m_rankSprite)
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
}

void GameSceneUI::DrawCountdown(int state, float timer)
{
    // WaitSync(0), Racing(3), Finished(4) の時は描画しない
    if (!m_countdownSprite || state == 0 || state == 3 || state == 4) return;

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
}