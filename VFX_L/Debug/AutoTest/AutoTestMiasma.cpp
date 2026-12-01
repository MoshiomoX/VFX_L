// ============================================================
// AutoTestMiasma.cpp
// TEMP-TEST: VFXL_BATTLE_AUTOTEST=miasma（VFXL_STAGE=3 = 遺跡で）
// 遺跡の瘴気（World/MiasmaField）：
//   1 秒   : 湧き停止・全消し・無敵・詠唱停止・HUD を隠す。正面 7m の柱の濃さ（湧いた量）
//   2.5 秒 : look idle（普段のカメラ）、look low（低い角度）
//   4 秒   : 竜巻くらいの風源が正面 7m を左から右へ 4 秒 → 風源の真ん中の柱がどこまで上がったか、look column1 / column2
//   9 秒   : 正面 7m で爆発の範囲（SWARM_AREA_SHAKE）→ 0.4 秒後 look blast、真ん中の柱
//   11 秒  : 左 5m でメテオの炎のレシピの範囲（熱 > 0）2 秒 → look fire、柱
//   14 秒  : プレイヤーの前で突風の風 → look gust
//   16〜22 秒: 晴れた所が戻るのを 2 秒毎に、22.5 秒 フレーム時間の内訳
//   23 秒  : 周り 8〜20m で一番霧の濃い所に試しの松明を立て（松明は切ったまま）、6m 手前に立つ → 28 秒 look torchoff →
//            松明を点ける → 34 秒 look torchon（晴れた穴と暖かい霧）、試しの松明を外して done
// ============================================================
#include "Debug/AutoTest/AutoTestCommon.h"
#include "Swarm/SwarmWindSources.h"
#include "World/MiasmaField.h"
#include "Debug/FrameProfiler.h"
#include "VFX_Editor/VFXId.h"

namespace
{
    class AutoTestMiasma final : public BattleAutoTest
    {
    public:
        using BattleAutoTest::BattleAutoTest;
        void UpdateGameplay(float) override { Run(); }

    private:
        void Run();
        void Probe(const char* tag, const Vector3& p);
        void Look(const Vector3& p, float dist, float pitch);
        Vector3 Front(float side, float ahead) const { return Vector3(m_Base.x + side, m_Base.y, m_Base.z + ahead); }
        void Area(const Vector3& at, float radius, float time, uint32_t flags, uint32_t vfx);
        Vector3 m_Base;
        Vector3 m_LookAt;
        Vector3 m_TorchAt, m_TorchFloor, m_Stand;
        int m_TestTorch = -1;   // 試しに足した松明の m_Torches の番号
    };
}

void AutoTestMiasma::Probe(const char* tag, const Vector3& p)
{
    float sum = 0.0f, top = 0.0f;
    float c[MiasmaField::kNY] = {};
    const bool ok = m_Miasma.DebugReadColumn(p, sum, top, c);
    char line[300];
    snprintf(line, sizeof(line), "miasma probe %s ok %d at (%.1f, %.1f) column %.3f top %.2f  h0 %.3f h0.9 %.3f h1.5 %.3f h3 %.3f h6 %.3f h9 %.3f",
        tag, ok ? 1 : 0, p.x, p.z, sum, top, c[0], c[3], c[5], c[10], c[20], c[30]);
    AutoTestLog(line);
}

void AutoTestMiasma::Look(const Vector3& p, float dist, float pitch)
{
    m_LookAt = Vector3(p.x, m_Grid.SampleHeight(p.x, p.z) + 0.9f, p.z);
    m_Camera.SetTargetOverride(&m_LookAt);
    auto& cam = m_Camera.Camera();
    cam.distance = dist;
    cam.SetPitch(pitch);
    cam.SnapToTarget();
}

void AutoTestMiasma::Area(const Vector3& at, float radius, float time, uint32_t flags, uint32_t vfx)
{
    Swarm::Area a;
    a.center = at;
    a.center.y = m_Grid.SampleHeight(at.x, at.z);
    a.radius = radius;
    a.halfHeight = 4.0f;
    a.damage = 0.0f;
    a.tickInterval = 1.0f;
    a.timeLeft = time;
    a.flags = flags;
    a.vfxType = vfx;
    m_Swarm.SpawnArea(a);
}

void AutoTestMiasma::Run()
{
    if (m_AutoStep == 0 && m_AutoTime >= 1.0f)
    {
        m_ShowWireframe = m_ShowWandDebug = m_ShowGridDebug = false;
        m_GameUI.hideAll = true;
        m_Mobs.Director().enabled = false;
        m_Swarm.KillAll();
        m_Registry.Get<HealthComponent>(m_Player).invincible = true;
        if (m_Registry.Has<WandComponent>(m_Player)) m_Registry.Get<WandComponent>(m_Player).castingPaused = true;
        m_Base = m_Registry.Get<TransformComponent>(m_Player).position;
        char line[160];
        snprintf(line, sizeof(line), "miasma start stage %d active %d", m_StageIndex, m_Miasma.Active() ? 1 : 0);
        AutoTestLog(line);
        Probe("front", Front(0.0f, 7.0f));
        Probe("player", m_Base);
        Look(Front(0.0f, 4.0f), 14.0f, 45.0f);
        m_AutoStep = 1;
    }
    if (m_AutoStep == 1 && m_AutoTime >= 2.5f) { AutoTestLog("miasma look idle"); Look(Front(0.0f, 6.0f), 11.0f, 18.0f); m_AutoStep = 2; }
    if (m_AutoStep == 2 && m_AutoTime >= 3.2f) { AutoTestLog("miasma look low"); m_AutoStep = 3; }

    // 竜巻くらいの風源が正面 7m を左から右へ（砂の自動テストと同じ強さ）
    if (m_AutoStep >= 3 && m_AutoStep <= 6 && m_AutoTime >= 4.0f)
    {
        const float t = m_AutoTime - 4.0f;
        Vector3 p = Front(-6.0f + 3.0f * t, 7.0f);
        p.y = m_Grid.SampleHeight(p.x, p.z);
        Swarm::WindSource w = {};
        w.pos[0] = p.x; w.pos[1] = p.y; w.pos[2] = p.z;
        w.radius = 5.5f;
        w.swirl = 13.0f;
        w.updraft = 4.5f;
        w.inflow = 1.8f;
        w.fade = 1.0f;
        if (t < 4.0f) m_Swarm.Wind().AddFrameSource(w);
        if (m_AutoStep == 3) { Look(Front(0.0f, 7.0f), 16.0f, 22.0f); m_AutoStep = 4; }
        if (m_AutoStep == 4 && t >= 2.0f)
        {
            AutoTestLog("miasma look column1");
            Probe("vortex core", p);
            Probe("vortex 2m", p + Vector3(0.0f, 0.0f, 2.0f));
            Probe("far", Front(0.0f, 20.0f));
            m_AutoStep = 5;
        }
        if (m_AutoStep == 5 && t >= 3.2f) { AutoTestLog("miasma look column2"); Probe("vortex core later", p); m_AutoStep = 6; }
        if (m_AutoStep == 6 && t >= 4.5f) { Probe("after vortex", Front(2.0f, 7.0f)); m_AutoStep = 7; }
    }
    if (m_AutoStep == 7 && m_AutoTime >= 9.0f)
    {
        Probe("before blast", Front(0.0f, 9.0f));
        Area(Front(0.0f, 9.0f), 3.0f, 0.3f, Swarm::kAreaShake, 0u);
        Look(Front(0.0f, 9.0f), 14.0f, 40.0f);
        m_AutoStep = 8;
    }
    if (m_AutoStep == 8 && m_AutoTime >= 9.4f) { AutoTestLog("miasma look blast"); Probe("blast", Front(0.0f, 9.0f)); m_AutoStep = 9; }
    if (m_AutoStep == 9 && m_AutoTime >= 11.0f)
    {
        const uint32_t vfx = m_Swarm.GetVFXTable().IndexOf(VFXId::MeteorBlast);
        Probe("before fire", Front(-5.0f, 5.0f));
        Area(Front(-5.0f, 5.0f), 2.5f, 2.0f, 0u, vfx);
        Look(Front(-5.0f, 5.0f), 14.0f, 40.0f);
        char line[80];
        snprintf(line, sizeof(line), "miasma fire recipe %u", vfx);
        AutoTestLog(line);
        m_AutoStep = 10;
    }
    if (m_AutoStep == 10 && m_AutoTime >= 12.5f) { AutoTestLog("miasma look fire"); Probe("fire", Front(-5.0f, 5.0f)); m_AutoStep = 11; }
    if (m_AutoStep == 11 && m_AutoTime >= 14.0f)
    {
        SwarmWindSources::Burst b;   // = CollisionTestScene::AddGustWindBurst（突風の魔法と同じ風）
        b.pos = Front(0.0f, 1.9f);
        b.radius = 3.4f;
        b.swirl = 11.0f;
        b.updraft = 3.5f;
        b.inflow = 1.2f;
        b.dir = Vector2(0.0f, 1.0f);
        b.push = 11.0f;
        b.life = 0.8f;
        m_Swarm.Wind().AddBurst(b);
        Look(Front(0.0f, 4.0f), 12.0f, 35.0f);
        m_AutoStep = 12;
    }
    if (m_AutoStep == 12 && m_AutoTime >= 14.4f) { AutoTestLog("miasma look gust"); Probe("gust", Front(0.0f, 3.0f)); m_AutoStep = 13; }
    if (m_AutoStep >= 13 && m_AutoStep <= 16 && m_AutoTime >= 16.0f + 2.0f * (m_AutoStep - 13))
    {
        char tag[40];
        snprintf(tag, sizeof(tag), "regrow fire t+%.0f", m_AutoTime - 11.0f);
        Probe(tag, Front(-5.0f, 5.0f));
        snprintf(tag, sizeof(tag), "regrow blast t+%.0f", m_AutoTime - 9.0f);
        Probe(tag, Front(0.0f, 9.0f));
        ++m_AutoStep;
    }
    if (m_AutoStep == 17 && m_AutoTime >= 22.5f)
    {
        Look(Front(0.0f, 4.0f), 14.0f, 45.0f);
        AutoTestLog(("  prof " + FrameProfiler::Get().Summary()).c_str());
        AutoTestLog("miasma look end");
        m_AutoStep = 18;
    }
    // ---- 松明：遺跡の本物の松明は部屋の中（霧が薄い）ばかりなので、周りで一番霧の濃い所に試しの松明を 1 本立てる。
    //      松明を切った絵 → 点けた絵（晴れた穴と暖かい霧）を同じ所から撮る。試しの松明は最後に外す ----
    if (m_AutoStep == 18 && m_AutoTime >= 23.0f)
    {
        m_Camera.SetTargetOverride(nullptr);
        m_Miasma.GetSettings().torches = false;
        const Vector3 pp = m_Registry.Get<TransformComponent>(m_Player).position;
        float best = -1.0f;
        int scanned = 0;
        for (float dz = -20.0f; dz <= 20.0f; dz += 2.0f)
            for (float dx = -20.0f; dx <= 20.0f; dx += 2.0f)
            {
                const float r = std::sqrt(dx * dx + dz * dz);
                if (r < 8.0f || r > 20.0f) continue;
                const Vector3 q(pp.x + dx, 0.0f, pp.z + dz);
                // 松明の周り 3m も歩ける所（壁の際は霧が 0 なので比べにならない）
                bool open = true;
                for (int k = 0; k < 8 && open; ++k)
                {
                    const float a = 0.7853982f * k;
                    if (!m_Grid.IsWalkableAt(q + Vector3(std::sin(a), 0.0f, std::cos(a)) * 3.0f)) open = false;
                }
                if (!open || !m_Grid.IsWalkableAt(q)) continue;
                float sum = 0.0f, top = 0.0f;
                if (!m_Miasma.DebugReadColumn(q, sum, top)) continue;
                ++scanned;
                if (sum > best) { best = sum; m_TorchFloor = q; }
            }
        char line[220];
        if (best < 0.0f)
        {
            snprintf(line, sizeof(line), "miasma torch test none (scanned %d)", scanned);
            AutoTestLog(line);
            m_AutoStep = 24;
        }
        else
        {
            const float gy = m_Grid.SampleHeight(m_TorchFloor.x, m_TorchFloor.z);
            m_TorchAt = Vector3(m_TorchFloor.x, gy + 2.4f, m_TorchFloor.z);
            m_TestTorch = (int)m_Torches.size();
            m_Torches.push_back(m_TorchAt);
            // 立つ所：松明から元の場所の向きに 6m（間も歩ける所）
            Vector3 dir(pp.x - m_TorchFloor.x, 0.0f, pp.z - m_TorchFloor.z);
            dir.Normalize();
            float r = 6.0f;
            for (; r > 3.0f; r -= 0.5f)
            {
                bool ok = true;
                for (float f = 0.25f; f <= 1.0f; f += 0.25f)
                    if (!m_Grid.IsWalkableAt(m_TorchFloor + dir * (r * f))) ok = false;
                if (ok) break;
            }
            const Vector3 s = m_TorchFloor + dir * r;
            m_Stand = Vector3(s.x, m_Grid.SampleHeight(s.x, s.z) + 0.9f, s.z);
            auto& tf = m_Registry.Get<TransformComponent>(m_Player);
            tf.position = m_Stand;
            if (m_Registry.Has<RigidbodyComponent>(m_Player)) m_Registry.Get<RigidbodyComponent>(m_Player).velocity = Vector3::Zero;
            snprintf(line, sizeof(line), "miasma torch test at (%.1f, %.1f) fog column %.3f stand %.1f m (scanned %d, real torches %d)",
                m_TorchFloor.x, m_TorchFloor.z, best, r, scanned, (int)m_Torches.size() - 1);
            AutoTestLog(line);
            m_AutoStep = 19;
        }
    }
    if (m_AutoStep >= 19 && m_AutoStep <= 21)
    {
        // カメラは松明を見て、プレイヤーの後ろから（SetYaw は x が逆向き）
        const Vector3 L(m_TorchFloor.x - m_Stand.x, 0.0f, m_TorchFloor.z - m_Stand.z);
        m_LookAt = Vector3(m_TorchFloor.x, m_Grid.SampleHeight(m_TorchFloor.x, m_TorchFloor.z) + 0.6f, m_TorchFloor.z);
        m_Camera.SetTargetOverride(&m_LookAt);
        auto& cam = m_Camera.Camera();
        cam.SetYaw(std::atan2(-L.x, L.z) * 57.29578f);
        cam.SetPitch(26.0f);
        cam.distance = 9.0f;
        cam.avoidOcclusion = false;
        m_PlayerControlSystem.testInput = true;
        m_PlayerControlSystem.testMove = Vector2::Zero;
    }
    if (m_AutoStep == 19 && m_AutoTime >= 28.0f)
    {
        Probe("torch off", m_TorchFloor);
        Probe("torch off 2m", m_TorchFloor + Vector3(2.0f, 0.0f, 0.0f));
        AutoTestLog("miasma look torchoff");
        m_AutoStep = 20;
    }
    if (m_AutoStep == 20 && m_AutoTime >= 28.6f) { m_Miasma.GetSettings().torches = true; m_AutoStep = 21; }
    if (m_AutoStep == 21 && m_AutoTime >= 34.0f)
    {
        Probe("torch on", m_TorchFloor);
        Probe("torch on 2m", m_TorchFloor + Vector3(2.0f, 0.0f, 0.0f));
        char line[80];
        snprintf(line, sizeof(line), "miasma torch inBox %d", m_Miasma.DebugTorchCount());
        AutoTestLog(line);
        AutoTestLog("miasma look torchon");
        m_AutoStep = 24;
    }
    if (m_AutoStep >= 24 && m_AutoStep < 99)
    {
        if (m_TestTorch >= 0 && m_TestTorch < (int)m_Torches.size()) m_Torches.erase(m_Torches.begin() + m_TestTorch);
        m_TestTorch = -1;
        m_Camera.SetTargetOverride(nullptr);
        m_PlayerControlSystem.testInput = false;
        m_Miasma.GetSettings().torches = true;
        AutoTestLog("miasma done");
        m_AutoStep = 99;
    }
}

REGISTER_BATTLE_AUTOTEST("miasma", AutoTestMiasma)
