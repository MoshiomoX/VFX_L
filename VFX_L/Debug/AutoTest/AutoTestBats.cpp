// ============================================================
// AutoTestBats.cpp
// TEMP-TEST: VFXL_BATTLE_AUTOTEST=bats
// 吸血コウモリ：HP 50 / 100・自然回復 0。正面 7m に動かない的 5 体（HP 10 万）、バックパックは吸血コウモリだけ。
// 0.25 秒ごとに `bats t bats bites hp healTotal`、最初に放った時から `look fly / bite / back`（自撮り）、
// 6 秒で `bats result bites <n> healed <HP> lost <的が失った HP の合計> hp <今>`
// ============================================================
#include "Debug/AutoTest/AutoTestCommon.h"

namespace
{
    constexpr float kTargetHp = 100000.0f;

    class AutoTestBats final : public BattleAutoTest
    {
    public:
        using BattleAutoTest::BattleAutoTest;
        void UpdateGameplay(float dt) override { Run(dt); }

    private:
        void Run(float dt);
        float m_First = -1.0f;
        float m_LogT = 0.0f;
        int m_Shots = 0;
    };
}

void AutoTestBats::Run(float dt)
{
    if (m_Registry.Has<LevelComponent>(m_Player)) m_Registry.Get<LevelComponent>(m_Player).experience = 0.0f;
    if (m_Registry.Has<ManaComponent>(m_Player))
    {
        auto& mp = m_Registry.Get<ManaComponent>(m_Player);
        mp.max = mp.current = 1.0e6f;
    }
    char line[200];
    const auto& bats = m_WeaponSystem.GetBats();

    if (m_AutoStep == 0 && m_AutoTime >= 1.0f)
    {
        m_ShowWireframe = m_ShowWandDebug = m_ShowGridDebug = false;
        m_Mobs.Director().enabled = false;
        m_Swarm.KillAll();
        auto& hp = m_Registry.Get<HealthComponent>(m_Player);
        hp.current = 50.0f;
        m_PlayerControlSystem.testInput = true;
        m_PlayerControlSystem.testMove = Vector2::Zero;
        m_GameUI.hideAll = true;
        if (m_Registry.Has<PlayerStatsComponent>(m_Player)) m_Registry.Get<PlayerStatsComponent>(m_Player).healthRegen = 0.0f;
        auto& bp = m_Registry.Get<BackpackComponent>(m_Player);
        ClearBackpackItems(bp);
        const int lo = BackpackComponent::GRID / 2 - 1;
        if (BackpackLogic::Place(bp, ItemID::VampireBats, lo, lo, 0) < 0) AutoTestLog("bats place FAILED");
        bp.dirty = true;
        const Vector3 o = m_Registry.Get<TransformComponent>(m_Player).position;
        const float gy = m_Swarm.GetAIParams().centerAboveFeet;
        for (int i = 0; i < 5; ++i)
        {
            const float x = o.x + ((float)i - 2.0f) * 1.2f, z = o.z + 7.0f;
            m_Swarm.SpawnEnemy(Vector3(x, m_Grid.SampleHeight(x, z) + gy, z), kTargetHp, 0.0f);
        }
        auto& cam = m_Camera.Camera();
        cam.SetYaw(-60.0f);
        cam.SetPitch(32.0f);
        cam.distance = 10.0f;
        cam.avoidOcclusion = false;
        cam.SnapToTarget();
        m_BatHealTotal = 0.0f;
        AutoTestLog("bats start");
        m_AutoStep = 1;
    }
    if (m_AutoStep != 1) return;
    if (m_First < 0.0f && !bats.empty()) m_First = m_AutoTime;
    if (m_First >= 0.0f)
    {
        const float t = m_AutoTime - m_First;
        if (m_Shots == 0 && t >= 0.25f) { AutoTestLog("bats look fly"); ++m_Shots; }
        if (m_Shots == 1 && m_WeaponSystem.GetBatBites() > 0) { AutoTestLog("bats look bite"); ++m_Shots; }
        if (m_Shots == 2)
        {
            bool back = false;
            for (const auto& b : bats) if (b.returning && b.heal > 0.0f && b.age - b.returnAt > 0.25f) back = true;
            if (back) { AutoTestLog("bats look back"); ++m_Shots; }
        }
    }
    m_LogT += dt;
    const float hpNow = m_Registry.Get<HealthComponent>(m_Player).current;
    if (m_LogT >= 0.25f)
    {
        m_LogT = 0.0f;
        snprintf(line, sizeof(line), "bats t %.2f bats %d bites %u hp %.1f healTotal %.1f",
            m_AutoTime, (int)bats.size(), m_WeaponSystem.GetBatBites(), hpNow, m_BatHealTotal);
        AutoTestLog(line);
    }
    if (m_AutoTime >= 7.5f)
    {
        std::vector<Swarm::Enemy> en;
        std::vector<uint32_t> st;
        float lost = 0.0f;
        if (m_Swarm.DebugReadEnemies(en, st))
            for (size_t i = 0; i < en.size() && i < st.size(); ++i)
                if (st[i] != Swarm::kStateDead) lost += kTargetHp - Swarm::HpFromFixed(en[i].hp);
        snprintf(line, sizeof(line), "bats result bites %u healed %.1f lost %.0f hp %.1f", m_WeaponSystem.GetBatBites(), m_BatHealTotal, lost, hpNow);
        AutoTestLog(line);
        AutoTestLog("bats done");
        m_AutoStep = 2;
    }
}

REGISTER_BATTLE_AUTOTEST("bats", AutoTestBats)
