// ============================================================
// AutoTestBossGate.cpp
// TEMP-TEST: VFXL_BATTLE_AUTOTEST=bossgate（VFXL_STAGE=2 VFXL_BOSS_TYPE=scorpion）
// 普段どおり雑魚が湧く中で、門の前で F を押して Boss を呼ぶ。以後 90 秒、毎フレーム
// GPU の Boss の数（BossInfo.alive）と StageDirector の段階を見て、変わった時に 1 行。
// 1 秒毎に `bossgate t stage infoAlive hp enemies move`、3 秒毎に look
// ============================================================
#include "Debug/AutoTest/AutoTestCommon.h"
#include "Swarm/SwarmReadback.h"
#include "Enemy/Boss/BossBrain.h"

namespace
{
    class AutoTestBossGate final : public BattleAutoTest
    {
    public:
        using BattleAutoTest::BattleAutoTest;
        void UpdateGameplay(float dt) override { m_Dt = dt; Run(); }

    private:
        void Run();
        const char* StageName() const
        {
            if (m_Stage.IsBossAlive()) return "alive";
            if (m_Stage.IsBossDefeated()) return "defeated";
            return m_Stage.CanRequestBoss() ? "none" : "summoned";
        }
        float m_T0 = 0.0f, m_NextLog = 0.0f, m_NextLook = 0.0f;
        uint32_t m_LastAlive = 0xFFFFFFFFu;
        const char* m_LastStage = "";
        uint32_t m_Frames = 0;
        float m_Dt = 0.0f;
        float m_NextBurrow = 0.0f, m_DefeatAt = -1.0f, m_NextDeathLook = 0.0f;
    };
}

void AutoTestBossGate::Run()
{
    char line[256];
    auto& tf = m_Registry.Get<TransformComponent>(m_Player);
    if (m_AutoStep == 0 && m_AutoTime >= 1.0f)
    {
        m_ShowWireframe = m_ShowWandDebug = m_ShowGridDebug = false;
        m_Registry.Get<HealthComponent>(m_Player).invincible = true;
        char hpEnv[16] = {};
        if (GetEnvironmentVariableA("VFXL_GATE_BOSSHP", hpEnv, sizeof(hpEnv)) > 0) m_Stage.bossHp = (float)atof(hpEnv);
        const float yaw = DirectX::XMConvertToRadians(m_Stage.GetPortalYaw());
        const Vector3 p = m_Stage.GetPortalCenter() + Vector3(std::sin(yaw), 0.0f, std::cos(yaw)) * 2.0f;
        tf.position = Vector3(p.x, m_Grid.SampleHeight(p.x, p.z) + 1.0f, p.z);
        m_Registry.Get<RigidbodyComponent>(m_Player).velocity = Vector3::Zero;
        m_AutoStep = 1;
    }
    else if (m_AutoStep == 1 && m_AutoTime >= 1.5f) { m_AutoInteract = true; m_AutoStep = 2; }
    else if (m_AutoStep == 2 && m_AutoTime >= 1.7f)
    {
        snprintf(line, sizeof(line), "bossgate used stage %s", StageName());
        AutoTestLog(line);
        m_T0 = m_AutoTime;
        m_AutoStep = 3;
    }
    else if (m_AutoStep == 3)
    {
        const float t = m_AutoTime - m_T0;
        ++m_Frames;
        const auto& info = m_Swarm.Readback().GetBossInfo();
        const char* st = StageName();
        if (info.alive != m_LastAlive || strcmp(st, m_LastStage) != 0)
        {
            snprintf(line, sizeof(line), "bossgate CHANGE t %.3f frame %u stage %s infoAlive %u hp %.0f",
                t, m_Frames, st, info.alive, Swarm::HpFromFixed(info.hp));
            AutoTestLog(line);
            m_LastAlive = info.alive;
            m_LastStage = st;
        }
        if (t >= m_NextLog)
        {
            m_NextLog += 1.0f;
            snprintf(line, sizeof(line), "bossgate t %.0f stage %s infoAlive %u hp %.0f enemies %u fps %.0f",
                t, st, info.alive, Swarm::HpFromFixed(info.hp), m_Swarm.GetCounters().aliveEnemies,
                (m_Dt > 0.0f ? 1.0f / m_Dt : 0.0f));
            AutoTestLog(line);
        }
        if (t >= m_NextLook)
        {
            m_NextLook += 3.0f;
            snprintf(line, sizeof(line), "bossgate look t%.0f", t);
            AutoTestLog(line);
        }
        if (GetEnvironmentVariableA("VFXL_GATE_LOAD", nullptr, 0) > 0 && t >= 15.0f && m_Swarm.GetCounters().aliveEnemies < 3500)
        {
            // 15 秒から雑魚を 3500 体まで足して GPU を重くする
            const Vector3 c = tf.position;
            for (int k = 0; k < 200; ++k)
            {
                const float a = (float)k * 0.618f * DirectX::XM_2PI + t, r = 8.0f + (float)(k % 40);
                m_Swarm.SpawnEnemy({ c.x + std::cos(a) * r, c.y, c.z + std::sin(a) * r }, 50.0f, 0.5f, Swarm::kEnemyKindMob);
            }
        }
        // 3 秒経ったら半径約 8m の円を走る（潜砂がプレイヤーを追う）
        if (t >= 3.0f && GetEnvironmentVariableA("VFXL_GATE_RUN", nullptr, 0) > 0)
        {
            m_PlayerControlSystem.testInput = true;
            m_PlayerControlSystem.testMove = Vector2(std::cos(t * 0.7f), std::sin(t * 0.7f));
        }
        // 潜砂の間は 0.25 秒毎に Boss の位置と look
        if (m_BossAttacks.Current() == BossMove::Burrow && t >= m_NextBurrow)
        {
            m_NextBurrow = t + 0.25f;
            const auto& bi = m_Swarm.Readback().GetBossInfo();
            snprintf(line, sizeof(line), "bossgate burrow t %.2f bossPos %.1f %.1f %.1f player %.1f %.1f %.1f infoAlive %u",
                t, bi.pos[0], bi.pos[1], bi.pos[2], tf.position.x, tf.position.y, tf.position.z, bi.alive);
            AutoTestLog(line);
            snprintf(line, sizeof(line), "bossgate look burrow%03.0f", t * 4.0f);
            AutoTestLog(line);
        }
        if (m_Stage.IsBossDefeated() && m_DefeatAt < 0.0f) m_DefeatAt = t;
        if (m_DefeatAt >= 0.0f && t - m_DefeatAt < 2.0f && t >= m_NextDeathLook)
        {
            m_NextDeathLook = t + 0.2f;
            snprintf(line, sizeof(line), "bossgate look death%03.0f", (t - m_DefeatAt) * 10.0f);
            AutoTestLog(line);
        }
        if (t >= 60.0f || (m_DefeatAt >= 0.0f && t - m_DefeatAt > 4.0f)) { AutoTestLog("bossgate done"); m_AutoStep = 4; }
    }
}

REGISTER_BATTLE_AUTOTEST("bossgate", AutoTestBossGate)
