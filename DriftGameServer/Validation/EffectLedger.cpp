#include "Validation/EffectLedger.h"

bool EffectLedger::IsWithin(uint32_t t, uint32_t start, uint32_t length, uint32_t tolerance)
{
    const int32_t sinceStart = static_cast<int32_t>(t - start);
    return sinceStart >= -static_cast<int32_t>(tolerance)
        && sinceStart <= static_cast<int32_t>(length + tolerance);
}

bool EffectLedger::IsSpinConfirmed(uint8_t clientId, uint32_t stateTimeMs) const
{
    const ClientEffects& effects = m_clients[clientId];
    return effects.hasSpin && IsWithin(stateTimeMs, effects.spinHitMs, OIL_SPIN_MS, SPIN_TOLERANCE_MS);
}

void EffectLedger::GrantItem(uint8_t clientId, ItemKind kind)
{
    // 持てるアイテムは1つ（新しい箱の中身で上書きされる。使ったダッシュの知らせは来ないので、上書きで消える）
    m_clients[clientId].hasDash = (kind == ItemKind::Dash);
}

void EffectLedger::ConfirmSpin(uint8_t clientId, uint32_t hitMs)
{
    ClientEffects& effects = m_clients[clientId];
    effects.hasSpin = true;
    effects.spinHitMs = hitMs;
}

EffectLedger::Check EffectLedger::Inspect(uint8_t clientId, uint32_t stateTimeMs, bool isBoosting, bool isSpinning)
{
    ClientEffects& effects = m_clients[clientId];
    Check check;

    if (isBoosting)
    {
        if (effects.hasBoost && IsWithin(stateTimeMs, effects.boostStartMs, BOOST_DURATION_MS, BOOST_TOLERANCE_MS))
        {
            // 使っている途中
        }
        else if (effects.hasDash)
        {
            // 持っていたダッシュを、ここで使い始めたとみなす
            effects.hasDash = false;
            effects.hasBoost = true;
            effects.boostStartMs = stateTimeMs;
            check.boostStarted = true;
        }
        else
        {
            check.boostAllowed = false;
            check.boostDenied = true;
        }
    }

    if (isSpinning)
    {
        check.spinConfirmed = IsSpinConfirmed(clientId, stateTimeMs);
    }
    return check;
}
