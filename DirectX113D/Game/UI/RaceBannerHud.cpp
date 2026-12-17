#include "Game/UI/RaceBannerHud.h"
#include "Game/Race/StartCountdown.h"

#include <algorithm>
#include <cmath>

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

    constexpr float COUNTDOWN_TOTAL_SEC = StartCountdown::COUNTDOWN_SEC; ///< カウントダウンの長さ（スタートの決め方と同じ値）
    constexpr float GOAL_TOTAL_SEC = 3.0f;                               ///< ゴール演出の長さ（タイマーは 3 から 0 へ減る）
}

void RaceBannerHud::Init(ID3D11Device* device)
{
    // カウントダウンUIの初期化（上の段に 3, 2, 1、下の段に GO!）
    m_countdown = std::make_unique<Sprite2D>();
    m_countdown->Load(device, "Asset/Texture/UI2/ui2_countdown.png");

    // ゴールUIの初期化
    m_goal = std::make_unique<Sprite2D>();
    m_goal->Load(device, "Asset/Texture/UI2/ui2_finish.png");

    m_band = std::make_unique<Sprite2D>();
    m_band->Load(device, "Asset/Texture/UI2/ui2_band.png");
    m_band->SetOriginCenter(); // 中心で傾ける
}

void RaceBannerHud::Update(float dt)
{
    // ImGuiからのリプレイボタンでオンになったテスト再生の時間を進める
    if (m_isCountdownPreview)
    {
        m_previewCountdownTimer -= dt;
        // -1.0秒（GO!!のフェードアウト完了）で再生終了
        if (m_previewCountdownTimer <= -1.0f)
        {
            m_isCountdownPreview = false;
        }
    }
    // GOALのテスト再生用タイマーを進める
    if (m_isGoalPreview)
    {
        m_previewGoalTimer -= dt;
        if (m_previewGoalTimer <= 0.0f) m_isGoalPreview = false;
    }
}

void RaceBannerHud::DrawPreviews(HudPainter& painter, const GameSceneUILayout& layout)
{
    // テスト再生中の場合は、本編の状態とは無関係にカウントダウンを描画する
    if (m_isCountdownPreview)
    {
        // タイマーが0以上ならカウントダウン(状態1)、0未満ならGO!!(状態2)として強制描画
        const int mockState = (m_previewCountdownTimer > 0.0f) ? 1 : 2;
        DrawCountdown(painter, layout, mockState, m_previewCountdownTimer);
    }
    // GOALのテスト再生描画
    if (m_isGoalPreview)
    {
        DrawGoal(painter, layout, m_previewGoalTimer);
    }
}

void RaceBannerHud::StartCountdownPreview()
{
    m_previewCountdownTimer = 2.99f;
    m_isCountdownPreview = true;
}

void RaceBannerHud::StartGoalPreview()
{
    // ゴール後の余韻である3.0秒からタイマーをスタートさせる
    m_previewGoalTimer = 3.0f;
    m_isGoalPreview = true;
}

void RaceBannerHud::DrawCountdown(HudPainter& painter, const GameSceneUILayout& layout, int state, float timer)
{
    // 状態が 1(Countdown) か 2(Go!!) の時以外は確実に描画をスキップする
    if (!m_countdown || (state != 1 && state != 2)) return;

    // 画像は上の段に 3, 2, 1（1マスは幅の 1/3）、下の段に GO!（幅いっぱい）。どちらも高さは半分
    const float cellW = m_countdown->GetWidth() / 3.0f;
    const float cellH = m_countdown->GetHeight() * 0.5f;
    const float baseRot = DirectX::XMConvertToRadians(layout.bandRotationDeg);
    const float cx = layout.countdownPos.x;
    const float cy = layout.countdownPos.y;

    if (state == 1) // Countdown (3, 2, 1)
    {
        // 帯：最初の 0.25 秒で真ん中から横へ開き、そのあとはゆっくり横へ流れる
        const float elapsed = COUNTDOWN_TOTAL_SEC - timer;
        const float open = EaseOutCubic(elapsed / 0.25f);
        const float drift = -30.0f * Clamp01(elapsed / COUNTDOWN_TOTAL_SEC);

        // 数字が変わった瞬間からの時間（0〜1 秒）。変わった瞬間に帯を少し揺らす
        const float sinceTick = 1.0f - (timer - std::floor(timer));
        const float shake = (sinceTick < 0.25f) ? std::sin(sinceTick * 60.0f) * 6.0f * (1.0f - sinceTick / 0.25f) : 0.0f;
        DrawBand(layout, 1.0f, open, drift, shake, 1.0f);

        // タイマーの整数部分で描画する数字を切り替える
        const int second = static_cast<int>(timer) + 1;
        const float u = (second == 3) ? 0.0f : (second == 2) ? 0.333f : 0.666f;
        m_countdown->SetUVRect(u, 0.0f, (second == 1) ? 0.334f : 0.333f, 0.5f);

        // 切り取った1マスの中心を原点にして、帯の中心に置く（拡大しても中心から外れない）
        m_countdown->SetOrigin(cellW * 0.5f, cellH * 0.5f);
        m_countdown->SetPos(cx + drift, cy + shake);

        // 残像：叩きつけた瞬間に、大きく広がりながら消える
        if (sinceTick < 0.35f)
        {
            const float k = sinceTick / 0.35f;
            const float echo = layout.countdownBaseScale * (1.0f + k * 1.6f);
            m_countdown->SetScale(echo, echo);
            m_countdown->SetRotation(baseRot);
            m_countdown->SetColor(1.0f, 1.0f, 1.0f, 0.4f * (1.0f - k));
            m_countdown->Draw();
        }

        // 本体：大きいところから行き過ぎ気味に縮んで止まり、少し傾きを戻す。次の数字の直前に膨らんで消える
        const float in = Clamp01(sinceTick / 0.18f);
        float scale = layout.countdownBaseScale * Lerp(1.9f, 1.0f, EaseOutBack(in));
        float alpha = Clamp01(sinceTick / 0.06f);
        if (sinceTick > 0.82f)
        {
            const float k = (sinceTick - 0.82f) / 0.18f;
            scale *= 1.0f + 0.25f * k;
            alpha *= 1.0f - k;
        }
        m_countdown->SetScale(scale, scale);
        m_countdown->SetRotation(baseRot + DirectX::XMConvertToRadians(-10.0f) * (1.0f - EaseOutCubic(in)));
        m_countdown->SetColor(1.0f, 1.0f, 1.0f, alpha);
        m_countdown->Draw();
        return;
    }

    // ---- GO!（タイマーは 0 から -1 へ減る） ----
    const float t = Clamp01(-timer);

    // 帯：GO! の後半で上下に縮んで閉じる
    const float squash = (t < 0.6f) ? 1.0f : 1.0f - EaseOutCubic((t - 0.6f) / 0.4f);
    DrawBand(layout, 1.0f, 1.0f, -30.0f, 0.0f, squash);

    // 画面全体を一瞬白く光らせる
    DrawFlash(painter, 0.45f * (1.0f - Clamp01(t / 0.2f)));

    // GO! も切り取った範囲（下の段）の中心で、帯の中心に置く
    m_countdown->SetUVRect(0.0f, 0.5f, 1.0f, 0.5f);
    m_countdown->SetOrigin(m_countdown->GetWidth() * 0.5f, cellH * 0.5f);
    m_countdown->SetPos(cx + layout.goOffset.x, cy + layout.goOffset.y);
    m_countdown->SetRotation(baseRot);

    const float goScale = layout.countdownBaseScale * 1.2f;
    if (t < 0.35f)
    {
        const float k = t / 0.35f;
        const float echo = goScale * (1.0f + k * 1.4f);
        m_countdown->SetScale(echo, echo);
        m_countdown->SetColor(1.0f, 1.0f, 1.0f, 0.45f * (1.0f - k));
        m_countdown->Draw();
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
    m_countdown->SetScale(scale, scale);
    m_countdown->SetColor(1.0f, 1.0f, 1.0f, alpha);
    m_countdown->Draw();
}

void RaceBannerHud::DrawGoal(HudPainter& painter, const GameSceneUILayout& layout, float timer)
{
    if (!m_goal || timer <= 0.0f) return;

    const float t = GOAL_TOTAL_SEC - timer; // ゴールしてからの時間
    const float fade = Clamp01(timer);      // 最後の 1 秒で消える

    // 帯：真ん中から開き、終わりぎわに上下に縮んで閉じる
    const float open = EaseOutCubic(t / 0.3f);
    const float squash = (timer < 0.4f) ? EaseOutCubic(timer / 0.4f) : 1.0f;
    const float drift = 20.0f - 40.0f * Clamp01(t / GOAL_TOTAL_SEC);
    DrawBand(layout, 1.0f, open, drift, 0.0f, squash);

    DrawFlash(painter, 0.4f * (1.0f - Clamp01(t / 0.25f)));

    // FINISH：右から滑り込んで止まり、そのあとはゆっくり大きくなる
    const float in = Clamp01((t - 0.05f) / 0.45f);
    const float slide = 900.0f * (1.0f - EaseOutCubic(in));
    const float scale = layout.goalScale * (1.0f + 0.06f * t);

    // 画像の中心を原点にして、拡大しても FINISH が帯の中心から外れないようにする
    m_goal->SetUVRect(0.0f, 0.0f, 1.0f, 1.0f);
    m_goal->SetOriginCenter();
    m_goal->SetRotation(DirectX::XMConvertToRadians(layout.bandRotationDeg));
    m_goal->SetScale(scale, scale);

    const float x = layout.goalPos.x + layout.goalOffset.x + drift;
    const float y = layout.goalPos.y + layout.goalOffset.y;

    // 滑り込んでいる間は、後ろに残像を2つ引く
    if (in < 1.0f)
    {
        const float trail = 1.0f - in;
        for (int i = 2; i >= 1; --i)
        {
            m_goal->SetPos(x + slide + 90.0f * i * trail, y);
            m_goal->SetColor(1.0f, 1.0f, 1.0f, 0.22f / i * trail);
            m_goal->Draw();
        }
    }

    m_goal->SetPos(x + slide, y);
    m_goal->SetColor(1.0f, 1.0f, 1.0f, fade);
    m_goal->Draw();
}

void RaceBannerHud::DrawBand(const GameSceneUILayout& layout, float alpha, float openRate, float offsetX, float offsetY, float squash)
{
    if (!m_band || alpha <= 0.0f || openRate <= 0.0f || squash <= 0.0f) return;

    // 原点は画像の中心（Init で SetOriginCenter）。中心の位置で傾け、中心から横（openRate）と縦（squash）に伸び縮みさせる
    m_band->SetRotation(DirectX::XMConvertToRadians(layout.bandRotationDeg));
    HudPainter::DrawTinted(m_band.get(), layout.bandPos.x + offsetX, layout.bandPos.y + offsetY,
        layout.bandScale.x * openRate, layout.bandScale.y * squash, 1.0f, 1.0f, 1.0f, alpha);
}

void RaceBannerHud::DrawFlash(HudPainter& painter, float alpha)
{
    Sprite2D* white = painter.White();
    if (!white || alpha <= 0.0f) return;

    // 白い四角（8x8）を内部解像度いっぱいに伸ばす
    HudPainter::DrawTinted(white, 0.0f, 0.0f, 1280.0f / white->GetWidth(), 720.0f / white->GetHeight(), 1.0f, 1.0f, 1.0f, alpha);
}
