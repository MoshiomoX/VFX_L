// ============================================================
// LifestealHeal.cpp
// ============================================================
#include "Player/LifestealHeal.h"
#include "Component/HealthComponent.h"
#include "imgui.h"

LifestealHeal::Result LifestealHeal::Update(float dt, float stolen, HealthComponent& hp, bool alive)
{
    Result r;
    if (!alive)
    {
        Reset();
        return r;
    }
    const float cap = (std::max)(0.0f, capPerSec * hp.max);
    m_Bank += (std::max)(0.0f, stolen) * ratio;
    if (cap > 0.0f) m_Bank = (std::min)(m_Bank, cap * bankSec);
    const float room = (std::max)(0.0f, hp.max - hp.current);
    const float heal = (cap > 0.0f) ? (std::min)({ m_Bank, cap * dt, room }) : (std::min)(m_Bank, room);
    if (heal > 0.0f)
    {
        hp.current += heal;
        m_Bank -= heal;
        m_Total += heal;
        m_Shown += heal;
        r.healed = heal;
    }
    if (room <= 0.0f) m_Bank = 0.0f;   // 満タンの間は溜めない（満タンで殴り続けた分が後から戻らないように）

    m_ShowTimer -= dt;
    if (m_ShowTimer <= 0.0f && m_Shown >= 0.5f)
    {
        m_ShowTimer = showInterval;
        r.showAmount = m_Shown;
        r.playFx = true;
        m_Shown = 0.0f;
    }
    return r;
}

void LifestealHeal::DrawImGui()
{
    if (!ImGui::TreeNode("吸血 (ルーン)")) return;
    ImGui::Text("回復の累計 %.1f   ため込み %.1f", m_Total, m_Bank);
    ImGui::DragFloat("割合", &ratio, 0.001f, 0.0f, 1.0f);
    ImGui::DragFloat("毎秒の上限 (最大 HP 比、0 = なし)", &capPerSec, 0.001f, 0.0f, 1.0f);
    ImGui::DragFloat("ため込み (秒)", &bankSec, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("表示の間隔", &showInterval, 0.01f, 0.05f, 3.0f);
    ImGui::TreePop();
}
