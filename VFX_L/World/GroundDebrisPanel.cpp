// ============================================================
// GroundDebrisPanel.cpp
// 地面の落ち葉の ImGui パネル（Grass Fire の後ろの「Ground Debris」）
// ============================================================
#include "World/GroundDebris.h"
#include "imgui.h"

void GroundDebris::DrawImGui()
{
    if (!ImGui::CollapsingHeader("地面の落ち葉")) return;

    auto& s = m_Settings;
    ImGui::Checkbox("有効##debris", &s.enabled);
    ImGui::SameLine();
    ImGui::Text("数 %d (%d x %d)%s", Count(), m_BufSide, m_BufSide, m_Ready ? "" : "  [未構築]");
    ImGui::TextDisabled("VFXL_NO_DEBRIS=1 で起動時からオフ");

    ImGui::SeparatorText("配置");
    int side = s.side;
    if (ImGui::SliderInt("格子の一辺の数", &side, 16, 160)) s.side = side;   // Render が buffer を作り直す
    ImGui::DragFloat("表示範囲", &s.window, 0.5f, 8.0f, 80.0f, "%.0f m");
    ImGui::Text("間隔 %.2f m", 2.0f * s.window / (float)(std::max)(s.side, 1));
    ImGui::SliderFloat("密度", &s.density, 0.0f, 1.0f);
    ImGui::DragFloat("サイズの倍率", &s.sizeMul, 0.02f, 0.2f, 4.0f);
    ImGui::DragFloat("端のフェード", &s.fadeWidth, 0.1f, 0.5f, 20.0f, "%.1f m");
    ImGui::DragFloat("最大傾斜##debris", &s.maxSlope, 0.02f, 0.1f, 5.0f);
    if (ImGui::Button("すべて置き直す")) m_ResetPending = true;

    ImGui::SeparatorText("動き");
    ImGui::DragFloat("舞い上がる風速", &s.liftWind, 0.05f, 0.1f, 20.0f, "%.2f m/s");
    ImGui::TextDisabled("現在の全体の風 %.2f .. %.2f m/s", m_Wind.speed * m_Wind.strength,
        (m_Wind.speed + m_Wind.gust) * m_Wind.strength);
    ImGui::DragFloat("重力##debris", &s.gravity, 0.1f, 0.0f, 30.0f);
    ImGui::DragFloat("空気抵抗##debris", &s.drag, 0.05f, 0.0f, 20.0f, "%.2f 1/s");
    ImGui::Text("終端落下速度 %.2f m/s", s.drag > 0.0f ? s.gravity / s.drag : 0.0f);
    ImGui::DragFloat("突風の風速", &s.gustSpeed, 0.1f, 0.0f, 40.0f, "%.1f m/s");
    ImGui::DragFloat("突風の時間", &s.gustTime, 0.01f, 0.05f, 2.0f, "%.2f s");
    ImGui::DragFloat("爆発の加速度", &s.blastAccel, 1.0f, 0.0f, 300.0f, "%.0f m/s^2");
    ImGui::Text("発生中の突風 %d", (int)m_Gusts.size());

    ImGui::SeparatorText("色 (ステージごと、Build 時に設定)");
    ImGui::ColorEdit3("落ち葉", &s.colorLeaf.x, ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("草の切れ端", &s.colorClip.x, ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("小枝", &s.colorTwig.x, ImGuiColorEditFlags_Float);
}
