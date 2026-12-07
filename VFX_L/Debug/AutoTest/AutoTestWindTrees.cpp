// ============================================================
// AutoTestWindTrees.cpp
// TEMP-TEST: VFXL_BATTLE_AUTOTEST=windtrees（草原）
// 風で揺れるプロシージャルの木（World/WindTrees）の見た目と揺れの連写（自撮り VFXL_SELF_SHOT）：
//   プレイヤーに一番近い高さ 3m 以上の木を横から見る。
//   calm（普段の風）→ 強い天気の風 windy1 / windy2 → 竜巻の風源が木の横を通る twister1〜3 → 木の横で爆発 blast1 / blast2
//   → 引いた絵 wide。`windtrees stats` に木・葉の数
// ============================================================
#include "Debug/AutoTest/AutoTestCommon.h"
#include "Swarm/SwarmWindSources.h"

namespace
{
    class AutoTestWindTrees final : public BattleAutoTest
    {
    public:
        using BattleAutoTest::BattleAutoTest;
        void UpdateGameplay(float) override { Run(); }

    private:
        void Run();
        void Shot(const char* name);
        Vector3 m_Root;
        float m_Height = 5.0f;
        Vector3 m_Look;
        int m_Next = 0;   // 次に撮る段
        int m_ProfLogged = 0;
    };
}

void AutoTestWindTrees::Shot(const char* name)
{
    char line[96];
    snprintf(line, sizeof(line), "windtrees look %s", name);
    AutoTestLog(line);
}

void AutoTestWindTrees::Run()
{
    if (m_Registry.Has<LevelComponent>(m_Player)) m_Registry.Get<LevelComponent>(m_Player).experience = 0.0f;
    const float t = m_AutoTime;

    if (m_AutoStep == 0 && t >= 1.0f)
    {
        m_ShowWireframe = m_ShowWandDebug = m_ShowGridDebug = false;
        m_Mobs.Director().enabled = false;
        m_Swarm.KillAll();
        m_Registry.Get<HealthComponent>(m_Player).invincible = true;
        m_Registry.Get<WandComponent>(m_Player).castingPaused = true;
        m_PlayerControlSystem.testInput = true;
        m_PlayerControlSystem.testMove = Vector2::Zero;
        m_GameUI.hideAll = true;
        m_Weather.eventsEnabled = false;

        // 一番近い背の高い木
        const Vector3 p = m_Registry.Get<TransformComponent>(m_Player).position;
        float best = 1e9f;
        for (int i = 0; i < m_WindTrees.TreeCount(); ++i)
        {
            Vector3 r; float h;
            if (!m_WindTrees.TreeSite(i, r, h) || h < 3.0f) continue;
            const float d = Vector3::Distance(r, p);
            if (d < best) { best = d; m_Root = r; m_Height = h; }
        }
        const auto& st = m_WindTrees.GetStats();
        char line[200];
        snprintf(line, sizeof(line), "windtrees stats trees %d bare %d shrubs %d verts %d leaves %d nearest %.1f m height %.1f",
            st.trees, st.bare, st.shrubs, st.vertices, st.leaves, best, m_Height);
        AutoTestLog(line);

        m_Look = m_Root + Vector3(0.0f, m_Height * 0.5f, 0.0f);
        m_Camera.SetTargetOverride(&m_Look);
        auto& cam = m_Camera.Camera();
        cam.distance = m_Height * 2.2f + 4.0f;
        cam.SetPitch(8.0f);
        cam.SetYaw(m_Weather.windYawDeg + 90.0f);   // 風を横から
        cam.avoidOcclusion = false;
        cam.SnapToTarget();
        m_AutoStep = 1;
        return;
    }
    if (m_AutoStep != 1) return;

    // 竜巻：木の横を風下へ 3 m/s で通る（毎フレーム出し直す風源）
    if (t >= 9.0f && t < 13.0f)
    {
        const float yaw = DirectX::XMConvertToRadians(m_Weather.windYawDeg);
        const Vector3 dir(std::cos(yaw), 0.0f, std::sin(yaw));
        const Vector3 side(-dir.z, 0.0f, dir.x);
        const Vector3 c = m_Root + side * 2.5f + dir * ((t - 11.0f) * 3.0f);
        Swarm::WindSource w = {};
        w.pos[0] = c.x; w.pos[1] = c.y; w.pos[2] = c.z;
        w.radius = 7.0f; w.swirl = 14.0f; w.updraft = 5.0f; w.inflow = 3.0f;
        w.fade = std::clamp((t - 9.0f) * 2.0f, 0.0f, 1.0f) * std::clamp((13.0f - t) * 2.0f, 0.0f, 1.0f);
        m_Swarm.Wind().AddFrameSource(w);
    }

    // 撮る直前（前の自撮りの止まりから 1 秒以上後）に FrameProfiler の内訳
    if ((m_ProfLogged == 0 && t >= 2.4f) || (m_ProfLogged == 1 && t >= 16.5f))
    {
        ++m_ProfLogged;
        AutoTestLog(("windtrees prof " + FrameProfiler::Get().Summary()).c_str());
    }

    struct Stage { float at; const char* name; };
    static const Stage kStages[] = {
        { 2.5f, "calm" }, { 3.0f, "" }, { 6.0f, "windy1" }, { 6.45f, "windy2" }, { 7.0f, "" },
        { 10.0f, "twister1" }, { 11.0f, "twister2" }, { 12.0f, "twister3" },
        { 14.0f, "" }, { 14.25f, "blast1" }, { 14.8f, "blast2" }, { 16.0f, "" }, { 16.6f, "wide" }, { 17.2f, "" } };
    while (m_Next < (int)std::size(kStages) && t >= kStages[m_Next].at)
    {
        const int k = m_Next++;
        switch (k)
        {
        case 1: m_Weather.windSpeed = 7.0f; m_Weather.windGust = 4.0f; break;   // 強い風
        case 4: m_Weather.windSpeed = 1.2f; m_Weather.windGust = 0.8f; break;
        case 8:
        {
            Swarm::Area a;
            const float yaw = DirectX::XMConvertToRadians(m_Weather.windYawDeg + 90.0f);
            a.center = m_Root + Vector3(std::cos(yaw), 0.0f, std::sin(yaw)) * 3.0f;
            a.center.y = m_Grid.SampleHeight(a.center.x, a.center.z);
            a.radius = 3.0f; a.halfHeight = 4.0f; a.damage = 0.0f; a.tickInterval = 1.0f; a.timeLeft = 0.3f;
            a.flags = Swarm::kAreaShake;
            m_Swarm.SpawnArea(a);
            break;
        }
        case 11:
        {
            auto& cam = m_Camera.Camera();
            cam.distance = 34.0f;
            cam.SetPitch(24.0f);
            break;
        }
        case 13:
            m_Camera.SetTargetOverride(nullptr);
            AutoTestLog("windtrees done");
            m_AutoStep = 2;
            break;
        default: break;
        }
        if (kStages[k].name[0]) Shot(kStages[k].name);
    }
}

REGISTER_BATTLE_AUTOTEST("windtrees", AutoTestWindTrees)
