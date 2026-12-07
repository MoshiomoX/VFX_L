// ============================================================
// SwarmReadback.cpp
// GPU → CPU の読み戻し（counter 以外）。写すのは Flush の終わり、読むのは次の Flush の頭（2〜3 フレーム遅れ）。
// ============================================================
#include "Swarm/SwarmReadback.h"
#include "Swarm/SwarmCoreTypes.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 先頭 16B = 今までの総数、以降 T × N の環を読み、前に読んだ所からの新しい分を out へ足す。
    // 総数は GPU で永久に累積されるので、読めなかったフレームがあっても次に読めた時に取りこぼさない
    // （環の長さを超えて溜まった分だけ捨てる）。stale = KillAll の前の写し：読んだ位置だけ進めて捨てる
    template <class T, uint32_t N>
    void ReadEventRing(const void* data, bool stale, uint32_t& readPos, std::vector<T>& out)
    {
        const auto* bytes = static_cast<const uint8_t*>(data);
        const uint32_t total = *reinterpret_cast<const uint32_t*>(bytes);
        const auto* ring = reinterpret_cast<const T*>(bytes + 16);

        uint32_t from = readPos;
        if (total - from > N) from = total - N;   // 溢れた分は捨てる
        if (stale) from = total;
        for (uint32_t n = from; n != total; ++n)
            out.push_back(ring[n % N]);
        readPos = total;
    }

    // 取り出し待ちが環の長さを超えたら古い物から捨てる
    template <class T>
    void TrimEvents(std::vector<T>& v, uint32_t maxCount)
    {
        if (v.size() > maxCount)
            v.erase(v.begin(), v.end() - maxCount);
    }
}

bool SwarmReadback::Create(ID3D11Device* device)
{
    if (!m_TriggerStaging.Create(device, kTriggerBytes)) return false;
    m_TriggerRead = 0;
    m_TriggerEvents.clear();
    if (!m_EnemyEventStaging.Create(device, kEnemyEventBytes)) return false;
    m_EnemyEventRead = 0;
    m_EnemyEvents.clear();
    if (!m_DamageTextStaging.Create(device, kDamageTextBytes)) return false;
    m_DamageTextRead = 0;
    m_DamageTexts.clear();

    if (!m_BossStaging.Create(device, sizeof(Swarm::BossInfo))) return false;
    m_BossInfo = {};
    if (!m_EliteStaging.Create(device, sizeof(Swarm::EliteInfoBlock))) return false;
    m_EliteInfo = {};
    if (!m_NearestTargetStaging.Create(device, sizeof(Swarm::NearestTarget))) return false;
    m_NearestTargetDist = 1.0e30f;

    if (!m_PlayerHitStaging.Create(device, sizeof(Swarm::PlayerHitInfo))) return false;
    m_LastPlayerHits = {};
    m_PendingPlayerHits = {};
    if (!m_AreaBirthStaging.Create(device, kAreaBirthBytes)) return false;
    m_LastAreaBirths = {};
    m_PendingShakes = 0;
    m_PendingAreaBirths = {};
    if (!m_LifestealStaging.Create(device, 16)) return false;
    m_LifestealLast = 0;
    m_LifestealPending = 0.0f;
    m_LifestealSeen = false;
    return true;
}

// ============================================================
// 写す
// ============================================================
void SwarmReadback::CopyFrame(ID3D11DeviceContext* ctx, const FrameSources& src)
{
    m_TriggerStaging.Copy(ctx, src.trigger);
    m_EnemyEventStaging.Copy(ctx, src.enemyEvents);
    m_DamageTextStaging.Copy(ctx, src.damageTexts);
    m_LifestealStaging.Copy(ctx, src.lifesteal);
    m_NearestTargetStaging.Copy(ctx, src.nearestTarget);
    m_PlayerHitStaging.Copy(ctx, src.playerHits);
    m_AreaBirthStaging.Copy(ctx, src.areaBirths);
}

void SwarmReadback::CopyBossInfo(ID3D11DeviceContext* ctx, ID3D11Buffer* src)
{
    m_BossStaging.Copy(ctx, src);
}

void SwarmReadback::CopyEliteInfo(ID3D11DeviceContext* ctx, ID3D11Buffer* src)
{
    m_EliteStaging.Copy(ctx, src);
}

// ============================================================
// 読む
// ============================================================
void SwarmReadback::ReadAll(ID3D11DeviceContext* ctx)
{
    m_Context = ctx;
    ReadBossInfo();
    ReadEliteInfo();
    ReadPlayerHits();
    ReadAreaBirths();
    ReadTriggerEvents();
    ReadEnemyEvents();
    ReadDamageTexts();
    ReadLifesteal();
    ReadNearestTarget();
    m_Context = nullptr;
}

void SwarmReadback::DiscardPending()
{
    m_TriggerStaging.MarkStale();
    m_EnemyEventStaging.MarkStale();
    m_DamageTextStaging.MarkStale();
    m_LifestealStaging.MarkStale();
    m_AreaBirthStaging.MarkStale();
    m_TriggerEvents.clear();
    m_EnemyEvents.clear();
    m_DamageTexts.clear();
    m_LifestealPending = 0.0f;
    m_PendingShakes = 0;
    m_PendingAreaBirths = {};
}

void SwarmReadback::ReadTriggerEvents()
{
    if (!m_TriggerStaging.TryRead(m_Context, [&](const void* data, bool stale)
        { ReadEventRing<Swarm::TriggerEvent, Swarm::kMaxTriggerEvents>(data, stale, m_TriggerRead, m_TriggerEvents); }))
        return;
    // 誰も取り出さない（杖が無いシーン）でも溜まり続けないように
    TrimEvents(m_TriggerEvents, Swarm::kMaxTriggerEvents);
}

void SwarmReadback::ReadEnemyEvents()
{
    if (!m_EnemyEventStaging.TryRead(m_Context, [&](const void* data, bool stale)
        { ReadEventRing<Swarm::EnemyEvent, Swarm::kMaxEnemyEvents>(data, stale, m_EnemyEventRead, m_EnemyEvents); }))
        return;
    TrimEvents(m_EnemyEvents, Swarm::kMaxEnemyEvents);
}

void SwarmReadback::ReadDamageTexts()
{
    if (!m_DamageTextStaging.TryRead(m_Context, [&](const void* data, bool stale)
        { ReadEventRing<Swarm::DamageText, Swarm::kMaxDamageTexts>(data, stale, m_DamageTextRead, m_DamageTexts); }))
        return;
    TrimEvents(m_DamageTexts, Swarm::kMaxDamageTexts);
}

void SwarmReadback::ReadBossInfo()
{
    // 読み戻しが続けて読めない（GPU が遅れている）時はコンソールに出す。Boss の様子は毎フレーム写すので目安になる
    constexpr uint32_t kStallLogFrames = 30;
    const uint32_t missed = m_BossStaging.MissRun();
    if (m_BossStaging.TryRead(m_Context, [&](const void* data, bool) { memcpy(&m_BossInfo, data, sizeof(Swarm::BossInfo)); }))
    {
        if (missed >= kStallLogFrames)
            std::cout << "[Swarm] readback resumed after " << missed << " frames" << std::endl;
    }
    else if (m_BossStaging.MissRun() == kStallLogFrames)
        std::cout << "[Swarm] readback stalled (" << kStallLogFrames << " frames)" << std::endl;
}

void SwarmReadback::ReadEliteInfo()
{
    // 新しい写しが読めた時だけ通し番号を進める
    const bool read = m_EliteStaging.TryRead(m_Context,
        [&](const void* data, bool) { memcpy(&m_EliteInfo, data, sizeof(Swarm::EliteInfoBlock)); });
    if (!read) return;
    m_EliteInfo.count = (std::min)(m_EliteInfo.count, Swarm::kMaxEliteInfo);
    ++m_EliteInfoSerial;
}

// 累計なので前回値との差分を足す（読めなかったフレームの分も次で拾える）。
// int の和は回り込んでも uint の引き算 → int で正しい差になる
void SwarmReadback::ReadPlayerHits()
{
    Swarm::PlayerHitInfo now;
    if (!m_PlayerHitStaging.TryRead(m_Context, [&](const void* data, bool) { memcpy(&now, data, sizeof(now)); }))
        return;

    auto diff = [](int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); };
    const float s = 1.0f / Swarm::kHitDirScale;
    PlayerHits& p = m_PendingPlayerHits;
    p.meleeDir += Vector2((float)diff(now.meleeX, m_LastPlayerHits.meleeX), (float)diff(now.meleeZ, m_LastPlayerHits.meleeZ)) * s;
    p.blastDir += Vector2((float)diff(now.blastX, m_LastPlayerHits.blastX), (float)diff(now.blastZ, m_LastPlayerHits.blastZ)) * s;
    p.melee += now.meleeCount - m_LastPlayerHits.meleeCount;
    p.blasts += now.blastCount - m_LastPlayerHits.blastCount;
    p.spikeDir += Vector2((float)diff(now.spikeX, m_LastPlayerHits.spikeX), (float)diff(now.spikeZ, m_LastPlayerHits.spikeZ)) * s;   // トゲ玉
    p.spikes += now.spikeCount - m_LastPlayerHits.spikeCount;
    p.windDir += Vector2((float)diff(now.windX, m_LastPlayerHits.windX), (float)diff(now.windZ, m_LastPlayerHits.windZ)) * s;   // 砂旋
    p.winds += now.windCount - m_LastPlayerHits.windCount;
    m_LastPlayerHits = now;
}

void SwarmReadback::ReadAreaBirths()
{
    std::array<uint32_t, kAreaBirthSlots> now = {};
    bool stale = false;
    if (!m_AreaBirthStaging.TryRead(m_Context, [&](const void* data, bool st)
        {
            memcpy(now.data(), data, sizeof(uint32_t) * kAreaBirthSlots);
            stale = st;
        }))
        return;
    // KillAll の前の写し：差分の基準だけ進めて、その間に生まれた範囲（音・揺れ）は捨てる
    if (!stale)
    {
        m_PendingShakes += now[0] - m_LastAreaBirths[0];
        for (uint32_t k = 0; k < Swarm::kAreaBirthKinds; ++k)
            m_PendingAreaBirths[k] += now[1 + k] - m_LastAreaBirths[1 + k];
    }
    m_LastAreaBirths = now;
}

void SwarmReadback::ReadLifesteal()
{
    uint32_t total = 0;
    bool stale = false;
    if (!m_LifestealStaging.TryRead(m_Context, [&](const void* data, bool st)
        {
            total = *static_cast<const uint32_t*>(data);
            stale = st;
        }))
        return;
    // KillAll の前の写しは前回値だけ進める（消した敵の分を後から回復させない）
    if (m_LifestealSeen && !stale)
        m_LifestealPending += Swarm::HpFromFixed(total - m_LifestealLast);   // 符号無しの差（溢れて一周しても正しい）
    m_LifestealLast = total;
    m_LifestealSeen = true;
}

void SwarmReadback::ReadNearestTarget()
{
    m_NearestTargetStaging.TryRead(m_Context, [&](const void* data, bool)
        {
            Swarm::NearestTarget t;
            std::memcpy(&t, data, sizeof(t));
            m_NearestTargetPos = { t.pos[0], t.pos[1], t.pos[2] };
            m_NearestTargetDist = t.dist;
            m_CloseNearCount = t.crowdCount;
        });
}

// ============================================================
// 取り出し
// ============================================================
void SwarmReadback::ConsumeTriggerEvents(std::vector<Swarm::TriggerEvent>& out)
{
    out.insert(out.end(), m_TriggerEvents.begin(), m_TriggerEvents.end());
    m_TriggerEvents.clear();
}

void SwarmReadback::ConsumeEnemyEvents(std::vector<Swarm::EnemyEvent>& out)
{
    out.insert(out.end(), m_EnemyEvents.begin(), m_EnemyEvents.end());
    m_EnemyEvents.clear();
}

void SwarmReadback::ConsumeDamageTexts(std::vector<Swarm::DamageText>& out)
{
    out.insert(out.end(), m_DamageTexts.begin(), m_DamageTexts.end());
    m_DamageTexts.clear();
}

float SwarmReadback::ConsumeLifesteal()
{
    const float d = m_LifestealPending;
    m_LifestealPending = 0.0f;
    return d;
}

bool SwarmReadback::GetNearestEnemy(Vector3& pos, float& dist) const
{
    if (!(m_NearestTargetDist < 1.0e29f)) return false;
    pos = m_NearestTargetPos;
    dist = m_NearestTargetDist;
    return true;
}

SwarmReadback::PlayerHits SwarmReadback::ConsumePlayerHits()
{
    const PlayerHits h = m_PendingPlayerHits;
    m_PendingPlayerHits = {};
    return h;
}

uint32_t SwarmReadback::ConsumeShakeAreas()
{
    const uint32_t n = m_PendingShakes;
    m_PendingShakes = 0;
    return n;
}

void SwarmReadback::ConsumeAreaBirths(std::array<uint32_t, Swarm::kAreaBirthKinds>& out)
{
    for (uint32_t k = 0; k < Swarm::kAreaBirthKinds; ++k) out[k] += m_PendingAreaBirths[k];
    m_PendingAreaBirths = {};
}
