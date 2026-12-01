// ============================================================
// WindTreesPanel.cpp
// 風で揺れる木の ImGui パネル（Ground Debris の後ろの「Wind Trees」）
// ============================================================
#include "World/WindTrees.h"
#include "imgui.h"

void WindTrees::DrawImGui()
{
    if (!ImGui::CollapsingHeader("風で揺れる木")) return;

    auto& s = m_Settings;
    ImGui::Checkbox("有効##wtrees", &s.enabled);
    ImGui::SameLine();
    ImGui::Text("木 %d / 枯れ木 %d / 低木 %d%s", m_Stats.trees, m_Stats.bare, m_Stats.shrubs, m_Ready ? "" : "  [未構築]");
    ImGui::Text("頂点 %d、葉 %d", m_Stats.vertices, m_Stats.leaves);

    ImGui::SeparatorText("形");
    ImGui::DragFloat("葉の密度", &s.leafDensity, 0.02f, 0.1f, 4.0f);
    ImGui::DragFloat("葉のサイズ", &s.leafSize, 0.02f, 0.2f, 4.0f);
    ImGui::DragFloat("木の高さの倍率", &s.treeHeightMul, 0.01f, 0.5f, 3.0f);
    ImGui::DragFloat("低木のしなり", &s.shrubFlex, 0.01f, 0.05f, 2.0f);
    if (ImGui::Button("再構築##wtrees")) Rebuild();

    ImGui::SeparatorText("揺れ");
    ImGui::DragFloat("傾き / 風速^2", &s.leanPerWind2, 0.0002f, 0.0f, 0.05f, "%.4f");
    ImGui::DragFloat("最大の傾き", &s.maxLean, 0.005f, 0.0f, 0.45f);
    ImGui::DragFloat("周波数 (高さ 5 m)", &s.freq, 0.01f, 0.05f, 3.0f, "%.2f Hz");
    ImGui::DragFloat("減衰##wtrees", &s.damping, 0.005f, 0.0f, 2.0f);
    ImGui::DragFloat("基準の風速", &s.windRef, 0.05f, 0.1f, 20.0f, "%.2f m/s");
    ImGui::DragFloat("乱れ", &s.turbulence, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("爆発の加速度##wtrees", &s.blastAccel, 1.0f, 0.0f, 400.0f, "%.0f m/s^2");
    ImGui::DragFloat("揺さぶりの減衰", &s.shakeDecay, 0.05f, 0.1f, 20.0f);
    ImGui::DragFloat("突風の風速##wtrees", &s.gustSpeed, 0.1f, 0.0f, 40.0f, "%.1f m/s");

    ImGui::SeparatorText("枝 / 葉");
    ImGui::DragFloat("枝の揺れ (無風時)", &s.branchIdle, 0.002f, 0.0f, 0.5f, "%.3f m");
    ImGui::DragFloat("枝の揺れ (風)", &s.branchWind, 0.005f, 0.0f, 1.0f, "%.3f m");
    ImGui::DragFloat("葉のはためき (無風時)", &s.flutterIdle, 0.005f, 0.0f, 2.0f, "%.3f rad");
    ImGui::DragFloat("葉のはためき (風)", &s.flutterWind, 0.005f, 0.0f, 3.0f, "%.3f rad");
    ImGui::DragFloat("揺さぶりの振幅", &s.shakeAmp, 0.005f, 0.0f, 1.0f, "%.3f m");
    ImGui::SliderFloat("樹冠の法線の混ぜ具合", &s.crownMix, 0.0f, 1.0f);
    ImGui::SliderFloat("内側の暗さ", &s.innerDark, 0.0f, 1.0f);
    ImGui::SliderFloat("葉の幅", &s.leafWidth, 0.1f, 1.0f);
    ImGui::SliderInt("影用の葉の間引き", &s.shadowThin, 1, 4);
    ImGui::ColorEdit3("樹皮", &s.barkColor.x);
    ImGui::ColorEdit3("枯れ木の樹皮", &s.bareColor.x);
    ImGui::ColorEdit3("葉", &s.leafColor.x);
    ImGui::ColorEdit3("葉 2", &s.leafColor2.x);
}
