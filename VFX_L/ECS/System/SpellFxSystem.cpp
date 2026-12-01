// ============================================================
// SpellFxSystem.cpp
// ============================================================
#include "ECS/System/SpellFxSystem.h"
#include "Swarm/AreaVFXPlayer.h"
#include "VFX_Editor/VFXId.h"
#include "Audio/AudioSystem.h"

#include "imgui.h"

using namespace DirectX::SimpleMath;

void SpellFxSystem::Update(float dt, const std::vector<WeaponSystem::TriggeredFx>& fx, const IceSpikeField::HeightFn& heightAt)
{
    for (const auto& f : fx)
    {
        if (f.id == ItemID::IceSpike) CastIceSpike(f.start, f.end, f.scale, heightAt, f.fanDeg);
    }
    m_IceSpikes.Update(dt);
}

void SpellFxSystem::CastIceSpike(const Vector3& start, const Vector3& end, float scale, const IceSpikeField::HeightFn& heightAt,
    float fanDeg)
{
    ++m_IceSpikeCasts;
    m_IceSpikes.Spawn(start, end, scale, heightAt, fanDeg);

    // 冷気・氷の欠片・光を線（扇なら弧にも）に沿って数か所（トゲが届く頃に出るよう、足元から順に。時間差は付けず同時に出す）
    Vector3 dir(end.x - start.x, 0.0f, end.z - start.z);
    const float length = dir.Length();
    if (particles && m_Player && m_Ctx && length > 1e-3f)
    {
        dir /= length;
        const float half = DirectX::XMConvertToRadians((std::max)(fanDeg, 0.0f));
        const float stepM = (std::max)(particleStep, 0.5f);
        for (float d = (std::min)(2.0f, length); d <= length + 0.01f; d += stepM)
        {
            const int across = (half > 0.0f) ? 1 + (int)(d * half * 2.0f / stepM) : 1;
            for (int k = 0; k < across; ++k)
            {
                const float a = (across == 1) ? 0.0f : (((float)k + 0.5f) / (float)across * 2.0f - 1.0f) * half;
                const Vector3 ray(dir.x * std::cos(a) + dir.z * std::sin(a), 0.0f, -dir.x * std::sin(a) + dir.z * std::cos(a));
                Vector3 p = start + ray * d;
                p.y = heightAt ? heightAt(p.x, p.z) : start.y + (end.y - start.y) * d / length;
                const uint32_t h = m_Player->Play(VFXDatabase::GetFile(VFXId::IceSpike), p, 2.5f, false, *m_Ctx);
                if (h) m_Player->RotateInstance(h, DirectX::XMConvertToDegrees(std::atan2(ray.x, ray.z)));
            }
        }
    }
    AudioSystem::Get().Play("ice_spike");
    AudioSystem::Get().Play("hit_ice");
}

void SpellFxSystem::DrawImGui(const Vector3& testStart, const Vector3& testEnd, const IceSpikeField::HeightFn& heightAt)
{
    ImGui::Text("アイススパイクの詠唱回数: %u", m_IceSpikeCasts);
    if (ImGui::Button("テスト詠唱 (プレイヤーの前方 8m)")) CastIceSpike(testStart, testEnd, 1.0f, heightAt, testFanDeg);
    ImGui::DragFloat("テスト用の扇の半角 (deg)", &testFanDeg, 0.5f, 0.0f, 80.0f);
    ImGui::Checkbox("霜のパーティクル (IceSpike.json)", &particles);
    ImGui::DragFloat("パーティクルの間隔 (m)", &particleStep, 0.1f, 0.5f, 10.0f);
    if (ImGui::TreeNode("アイススパイク (IceSpikeField)"))
    {
        m_IceSpikes.DrawImGui();
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("回る剣 (BladeField)"))
    {
        m_Blades.DrawImGui();
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("吸血コウモリ (BatField)"))
    {
        m_Bats.DrawImGui();
        ImGui::TreePop();
    }
}
