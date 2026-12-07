// ============================================================
// AutoTestBlades.cpp
// TEMP-TEST: VFXL_BATTLE_AUTOTEST=blades
// 回る剣（AreaProfile::Kind::Blades）：
//   A 魔剣の輪だけ。周り 1.8m に動かない的 8 体 + 5.5m に 4 体（HP 10 万）。最初の 1 回（3 秒）が終わったら
//     `blades A near <受けた HP の平均> hits <平均 / 1 回の威力> far <遠い的の平均>`（近い的は剣の通過の数だけ、遠い的は 0）
//   B 回旋斬だけ。周り 2.0m に 8 体 + 5.5m に 4 体。最初の 1 回が終わったら同じ形で `blades B ...`（近い的はちょうど 1 回）
//   それぞれ `blades look ring1 / ring2 / slash1 / slash2`（自撮り）
// ============================================================
#include "Debug/AutoTest/AutoTestCommon.h"
#include "Swarm/SwarmWindSources.h"
#include "Swarm/AreaProfile.h"

namespace
{
    constexpr float kTargetHp = 100000.0f;

    class AutoTestBlades final : public BattleAutoTest
    {
    public:
        using BattleAutoTest::BattleAutoTest;
        void UpdateGameplay(float dt) override { Run(dt); }

    private:
        void Run(float dt);
        void LogWind(const char* phase);
        void Setup(ItemID id, float nearR);
        void Report(const char* phase, float hitDamage);

        Vector3 m_Origin;
        float m_NearR = 1.8f;
        float m_PhaseT = 0.0f;
        float m_FirstCast = -1.0f;
        int m_Shots = 0;
    };
}

void AutoTestBlades::Setup(ItemID id, float nearR)
{
    m_Swarm.KillAll();
    auto& bp = m_Registry.Get<BackpackComponent>(m_Player);
    ClearBackpackItems(bp);
    const int lo = BackpackComponent::GRID / 2 - 1;
    if (BackpackLogic::Place(bp, id, lo, lo, 0) < 0) AutoTestLog("blades place FAILED");
    bp.dirty = true;
    m_Origin = m_Registry.Get<TransformComponent>(m_Player).position;
    m_NearR = nearR;
    const float gy = m_Swarm.GetAIParams().centerAboveFeet;
    for (int i = 0; i < 8; ++i)
    {
        const float a = DirectX::XM_2PI * (float)i / 8.0f;
        const float x = m_Origin.x + std::sin(a) * nearR, z = m_Origin.z + std::cos(a) * nearR;
        m_Swarm.SpawnEnemy(Vector3(x, m_Grid.SampleHeight(x, z) + gy, z), kTargetHp, 0.0f);
    }
    for (int i = 0; i < 4; ++i)
    {
        const float a = DirectX::XM_2PI * ((float)i + 0.5f) / 4.0f;
        const float x = m_Origin.x + std::sin(a) * 5.5f, z = m_Origin.z + std::cos(a) * 5.5f;
        m_Swarm.SpawnEnemy(Vector3(x, m_Grid.SampleHeight(x, z) + gy, z), kTargetHp, 0.0f);
    }
    m_PhaseT = 0.0f;
    m_FirstCast = -1.0f;
    m_Shots = 0;
}

void AutoTestBlades::Report(const char* phase, float hitDamage)
{
    std::vector<Swarm::Enemy> en;
    std::vector<uint32_t> st;
    float nearSum = 0.0f, farSum = 0.0f, nearMin = 1e9f, nearMax = 0.0f, nearDist = 0.0f;
    int nearN = 0, farN = 0;
    if (m_Swarm.DebugReadEnemies(en, st))
    {
        for (size_t i = 0; i < en.size() && i < st.size(); ++i)
        {
            if (st[i] == Swarm::kStateDead) continue;
            const float d = Vector2(en[i].position.x - m_Origin.x, en[i].position.z - m_Origin.z).Length();
            const float lost = kTargetHp - Swarm::HpFromFixed(en[i].hp);
            // 近い的は回旋斬の押しで少し外へ動く
            if (d < 4.2f) { nearSum += lost; nearDist += d; ++nearN; nearMin = (std::min)(nearMin, lost); nearMax = (std::max)(nearMax, lost); }
            else if (d < 7.5f) { farSum += lost; ++farN; }
        }
    }
    const float nearAvg = nearN ? nearSum / nearN : 0.0f;
    char line[256];
    snprintf(line, sizeof(line), "blades %s near %.1f (n %d min %.0f max %.0f dist %.2f -> %.2f) hits %.2f far %.1f (n %d) blades %d",
        phase, nearAvg, nearN, nearN ? nearMin : 0.0f, nearMax, m_NearR, nearN ? nearDist / nearN : 0.0f,
        nearAvg / (std::max)(hitDamage, 1.0f),
        farN ? farSum / farN : 0.0f, farN, (int)m_WeaponSystem.GetBladeSets().size());
    AutoTestLog(line);
}

// 剣の通る所（中心から剣の真ん中の距離、4 方向）の局所の風：回る向きの成分（+ = 剣と同じ向き）と外向きの成分の平均
void AutoTestBlades::LogWind(const char* phase)
{
    const auto& sets = m_WeaponSystem.GetBladeSets();
    if (sets.empty()) { AutoTestLog("blades wind no blades"); return; }
    const auto& b = sets[0];
    const float mid = b.radius - b.length * 0.5f;
    const float dirSign = b.spin >= 0.0f ? 1.0f : -1.0f;
    float tang = 0.0f, out = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        const float a = DirectX::XM_PIDIV2 * (float)i;
        const Vector3 o(std::sin(a), 0.0f, std::cos(a));
        const Vector3 t = Vector3(std::cos(a), 0.0f, -std::sin(a)) * dirSign;   // 剣の進む向き
        const Vector3 w = m_Swarm.Wind().Local().Air(b.center.x + o.x * mid, b.center.z + o.z * mid);
        tang += w.Dot(t) * 0.25f;
        out += w.Dot(o) * 0.25f;
    }
    char line[160];
    snprintf(line, sizeof(line), "blades wind %s along %.2f out %.2f (m/s at %.2fm)", phase, tang, out, mid);
    AutoTestLog(line);
}

void AutoTestBlades::Run(float dt)
{
    if (m_Registry.Has<LevelComponent>(m_Player)) m_Registry.Get<LevelComponent>(m_Player).experience = 0.0f;
    if (m_Registry.Has<ManaComponent>(m_Player))
    {
        auto& mp = m_Registry.Get<ManaComponent>(m_Player);
        mp.max = mp.current = 1.0e6f;
    }
    m_PhaseT += dt;
    const auto& sets = m_WeaponSystem.GetBladeSets();

    if (m_AutoStep == 0 && m_AutoTime >= 1.0f)
    {
        m_ShowWireframe = m_ShowWandDebug = m_ShowGridDebug = false;
        m_Mobs.Director().enabled = false;
        m_Registry.Get<HealthComponent>(m_Player).invincible = true;
        m_PlayerControlSystem.testInput = true;
        m_PlayerControlSystem.testMove = Vector2::Zero;
        m_GameUI.hideAll = true;
        auto& cam = m_Camera.Camera();
        cam.SetPitch(40.0f);
        cam.distance = 9.0f;
        cam.avoidOcclusion = false;
        cam.SnapToTarget();
        Setup(ItemID::SwordRing, 1.8f);
        AutoTestLog("blades start A");
        m_AutoStep = 1;
    }
    // ---- A 魔剣の輪 ----
    if (m_AutoStep == 1)
    {
        if (m_FirstCast < 0.0f && !sets.empty()) m_FirstCast = m_PhaseT;
        if (m_FirstCast >= 0.0f)
        {
            const float t = m_PhaseT - m_FirstCast;
            if (m_Shots == 0 && t >= 0.08f) { AutoTestLog("blades look ring0"); ++m_Shots; }
            if (m_Shots == 1 && t >= 1.0f) { AutoTestLog("blades look ring1"); LogWind("A"); ++m_Shots; }
            if (m_Shots == 2 && t >= 1.9f) { AutoTestLog("blades look ring2"); ++m_Shots; }
            if (t >= 3.4f)
            {
                Report("A", AreaProfileDB::At(AreaProfileDB::IndexOf("SwordRing")).damage);
                Setup(ItemID::SpinSlash, 2.0f);
                AutoTestLog("blades start B");
                m_AutoStep = 2;
            }
        }
        else if (m_PhaseT > 6.0f) { AutoTestLog("blades A never cast"); m_AutoStep = 2; }
    }
    // ---- B 回旋斬 ----
    if (m_AutoStep == 2)
    {
        if (m_FirstCast < 0.0f && !sets.empty()) m_FirstCast = m_PhaseT;
        if (m_FirstCast >= 0.0f)
        {
            const float t = m_PhaseT - m_FirstCast;
            if (m_Shots == 0 && t >= 0.10f) { AutoTestLog("blades look slash1"); ++m_Shots; }
            if (m_Shots == 1 && t >= 0.22f) { AutoTestLog("blades look slash2"); LogWind("B"); ++m_Shots; }
            if (t >= 0.9f)
            {
                Report("B", AreaProfileDB::At(AreaProfileDB::IndexOf("SpinSlash")).damage);
                AutoTestLog("blades done");
                m_AutoStep = 3;
            }
        }
        else if (m_PhaseT > 6.0f) { AutoTestLog("blades B never cast"); AutoTestLog("blades done"); m_AutoStep = 3; }
    }
}

REGISTER_BATTLE_AUTOTEST("blades", AutoTestBlades)
