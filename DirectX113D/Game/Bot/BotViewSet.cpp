#include "Game/Bot/BotViewSet.h"
#include "Game/Bot/LocalBotManager.h"

#include <algorithm>

void BotViewSet::Init(ID3D11Device* device, HWND owner, ISoundPlayer& sound)
{
    m_device = device;
    m_owner = owner;
    m_sound = &sound;
}

void BotViewSet::Sync(const LocalBotManager& bots)
{
    if (!m_device) return;

    // 閉じるボタンで閉じたウィンドウは、F7 を押すまで開き直さない
    for (const std::unique_ptr<BotViewWindow>& view : m_views)
    {
        if (view->IsCloseRequested()) m_dismissed.insert(view->GetBotNumber());
    }
    std::erase_if(m_views, [](const std::unique_ptr<BotViewWindow>& view) { return view->IsCloseRequested(); });

    // 外された bot のウィンドウは閉じる（同じ番号は使い回さないので、閉じた印も捨てる）
    std::erase_if(m_views, [&bots](const std::unique_ptr<BotViewWindow>& view) { return !bots.FindByNumber(view->GetBotNumber()); });
    std::erase_if(m_dismissed, [&bots](int number) { return !bots.FindByNumber(number); });

    // 足された bot のウィンドウを、足した順に開く（部屋に入った時点から映す）
    for (int i = 0; i < bots.GetBotCount() && m_views.size() < MAX_VIEWS; ++i)
    {
        const int number = bots.GetBotAt(i)->GetNumber();
        if (!IsOpen(number) && !m_dismissed.contains(number)) OpenFor(number);
    }
}

void BotViewSet::Toggle(const LocalBotManager& bots)
{
    if (!m_views.empty())
    {
        for (const std::unique_ptr<BotViewWindow>& view : m_views) m_dismissed.insert(view->GetBotNumber());
        m_views.clear();
        return;
    }

    // 全部閉じていたら、閉じた印を消して、部屋にいる bot の分を開く
    m_dismissed.clear();
    Sync(bots);
}

void BotViewSet::BeginRace(const Camera& camera)
{
    m_raceCamera = &camera;
    if (!m_sound) return;

    for (const std::unique_ptr<BotViewWindow>& view : m_views)
    {
        view->BeginRace(m_device, *m_sound, camera);
    }
}

void BotViewSet::EndRace(const Camera* camera)
{
    if (camera && camera == m_raceCamera) m_raceCamera = nullptr;
}

void BotViewSet::RenderWaiting(ID3D11DeviceContext* context, const LocalBotManager& bots, float dt)
{
    for (const std::unique_ptr<BotViewWindow>& view : m_views)
    {
        // レースの画面が描いたウィンドウはそのまま（このフレームはもう出してある）
        if (view->ConsumeRendered()) continue;

        view->ShowWaiting(bots.FindByNumber(view->GetBotNumber()), dt);
        view->Render(context, nullptr, nullptr);
        view->ConsumeRendered();
    }
}

bool BotViewSet::OpenFor(int botNumber)
{
    // 開いた順に、重ならないように並べる
    auto view = std::make_unique<BotViewWindow>(botNumber);
    if (!view->Open(m_device, m_owner, static_cast<int>(m_views.size()))) return false;

    // レースの途中で開いた時は、すぐレース用にする
    if (m_raceCamera && m_sound) view->BeginRace(m_device, *m_sound, *m_raceCamera);
    m_views.push_back(std::move(view));
    return true;
}

bool BotViewSet::IsOpen(int botNumber) const
{
    return std::any_of(m_views.begin(), m_views.end(),
        [botNumber](const std::unique_ptr<BotViewWindow>& view) { return view->GetBotNumber() == botNumber; });
}
