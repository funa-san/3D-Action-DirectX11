#include "Game/UI/GameSceneUI.h"

void GameSceneUI::Init(ID3D11Device* device, ISoundPlayer& sound)
{
    // レイアウトをJSONから読み込む（無ければ既定値）
    m_layout = GameSceneUILayout::LoadOrDefault(m_uiConfigPath);

    // 共通の画像と、部分ごとの画像を読み込む
    m_painter.Init(device);
    m_speedMeter.Init(device);
    m_item.Init(device);
    m_lapRank.Init(device);
    m_banner.Init(device);
    m_result.Init(device, sound);

    // 初期状態の表示設定
    UpdateLap(1);
    UpdateSpeed(0);
}

void GameSceneUI::Update(float dt)
{
    m_banner.Update(dt);
    m_speedMeter.Update(dt, m_layout);
}

void GameSceneUI::UpdateStandings(const std::array<StandingRow, MAX_RACE_PLAYERS>& rowsInOrder, int count, int localSlot)
{
    m_standings.SetRows(rowsInOrder, count);
    m_result.SetLocalSlot(localSlot);
}

void GameSceneUI::Draw(int state, bool isLocalDriving)
{
    // スピードメーターはカウントダウン(1)～レース中(3)と、誰かがゴールした後(4)でも自分がまだ走っている間に表示（エディタのプレビュー中はいつでも）
    const bool showSpeed = (state >= 1 && state <= 3) || (state == 4 && isLocalDriving) || m_speedMeter.IsPreviewActive();

    // ラップと順位はカウントダウン(1)～ゴール直後(4)まで表示
    const bool showRankAndLap = (state >= 1 && state <= 4);

    // 他車の上の札は、ほかの UI の下に描く（順位表やメーターを隠さない）
    if (showRankAndLap) m_nameTags.Draw(m_painter);

    // 描く順番は前と同じ（後に描いたものが上に重なる）
    if (showSpeed) m_speedMeter.Draw(m_painter, m_layout);       // 右下のスピードメーター
    if (showRankAndLap) m_standings.Draw(m_painter, m_layout);   // 左上の順位表
    m_item.Draw(m_painter, m_layout);                            // 左下のアイテム（出すかは GameScene が UpdateItem で決める）
    m_compare.Draw(m_painter, m_layout);                         // 上の真ん中の、先読みの見比べ（F3 の時だけ）
    if (showRankAndLap) m_lapRank.Draw(m_painter, m_layout);     // 周回と順位

    // エディタのプレビュー（本編の状態とは関係なく描く）
    m_banner.DrawPreviews(m_painter, m_layout);
    m_result.DrawPreview(m_painter, m_layout);
}

void GameSceneUI::UpdateItemHud(const ItemHudState& hud)
{
    m_item.SetItem(hud.isVisible, hud.item);
    m_item.SetItemNotice(hud.notice);
    m_item.SetOilNotice(hud.oilNotice);
}

void GameSceneUI::DrawFade(float alpha)
{
    if (alpha <= 0.0f) return;
    HudPainter::DrawTinted(m_painter.White(), 0.0f, 0.0f, 1280.0f / 8.0f, 720.0f / 8.0f, 0.0f, 0.0f, 0.0f, alpha);
}

void GameSceneUI::DrawRanking(const std::array<int, MAX_RACE_PLAYERS>& finalRanking, const std::array<float, MAX_RACE_PLAYERS>& finalTimes)
{
    m_result.DrawRanking(m_painter, m_layout, finalRanking, finalTimes);
}
