// ============================================================
// WaterSurfacePanel.cpp
// 水面の ImGui パネル（Ground Debris の後ろの「Water」）
// ============================================================
#include "World/WaterSurface.h"
#include "imgui.h"

void WaterSurface::DrawImGui()
{
    if (!ImGui::CollapsingHeader("水面 (池)")) return;

    auto& s = m_Settings;
    ImGui::Checkbox("有効##water", &s.enabled);
    ImGui::SameLine();
    ImGui::Text("池のマス %u、三角形 %u", m_PondCells, m_VertexCount / 3);
    ImGui::TextDisabled("VFXL_NO_WATER=1 で起動時からオフ");
    ImGui::TextDisabled("雨 %.2f  砂嵐 %.2f  風 %.2f .. %.2f m/s", m_Rain, m_Turbid,
        m_Wind.speed * m_Wind.strength, (m_Wind.speed + m_Wind.gust) * m_Wind.strength);

    ImGui::SeparatorText("見た目");
    ImGui::ColorEdit3("浅瀬の色", &s.shallowColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat("浅瀬のアルファ", &s.shallowAlpha, 0.0f, 1.0f);
    ImGui::ColorEdit3("深みの色", &s.deepColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat("深みのアルファ", &s.deepAlpha, 0.0f, 1.0f);
    ImGui::DragFloat("深みになる距離", &s.deepDist, 0.05f, 0.1f, 8.0f, "%.2f m");
    ImGui::ColorEdit3("泡の色", &s.foamColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::DragFloat("泡の幅", &s.foamWidth, 0.01f, 0.0f, 1.0f, "%.2f m");
    ImGui::ColorEdit3("濁り (砂嵐)", &s.turbidColor.x, ImGuiColorEditFlags_Float);
    ImGui::SliderFloat("空の映り込み", &s.skyReflect, 0.0f, 1.0f);
    ImGui::DragFloat("太陽のきらめき", &s.specStrength, 0.05f, 0.0f, 10.0f);

    ImGui::SeparatorText("風のさざ波 (空気が動く所だけ)");
    ImGui::DragFloat("無風とみなす風速", &s.calmWind, 0.05f, 0.0f, 20.0f, "%.2f m/s");
    ImGui::DragFloat("最大になる風速", &s.fullWind, 0.05f, 0.1f, 30.0f, "%.2f m/s");
    ImGui::DragFloat("傾き##wave", &s.waveNormal, 0.01f, 0.0f, 3.0f);
    ImGui::DragFloat("細かさ", &s.waveScale, 0.02f, 0.1f, 8.0f, "%.2f / m");
    ImGui::DragFloat("流れ", &s.waveFlow, 0.01f, 0.0f, 2.0f, "風速の %.2f 倍");
    ImGui::SliderFloat("暗くする量", &s.windDarken, 0.0f, 0.6f);

    ImGui::SeparatorText("波紋 (波動場)");
    ImGui::DragFloat("波の速度", &s.rippleSpeed, 0.01f, 0.0f, 4.0f, "%.2f m/s");
    ImGui::DragFloat("減衰##ripple", &s.rippleDamping, 0.01f, 0.0f, 6.0f, "%.2f 1/s");
    ImGui::DragFloat("傾き##ripple", &s.rippleNormal, 0.05f, 0.0f, 30.0f);
    ImGui::DragFloat("波頭の高さ", &s.rippleCrest, 0.0005f, 0.0005f, 0.1f, "%.4f m");
    ImGui::DragFloat("足踏み", &s.stepStrength, 0.002f, 0.0f, 0.5f, "%.3f m");
    ImGui::DragFloat("足踏みの半径", &s.stepRadius, 0.01f, 0.05f, 2.0f, "%.2f m");
    ImGui::DragFloat("水中を歩く波", &s.wadeStrength, 0.001f, 0.0f, 0.1f, "%.3f");
    ImGui::Checkbox("雑魚が水中を歩くと波紋を出す", &s.mobWake);
    ImGui::DragFloat("雑魚の航跡", &s.mobWakeStrength, 0.001f, 0.0f, 0.3f, "%.3f");
    ImGui::DragFloat("雑魚の足踏み", &s.mobStepStrength, 0.002f, 0.0f, 0.3f, "%.3f");
    ImGui::DragFloat("雑魚の歩幅", &s.mobStride, 0.05f, 0.2f, 5.0f, "%.2f m");
    ImGui::DragFloat("雑魚の航跡の半径", &s.mobWakeRadius, 0.01f, 0.05f, 2.0f, "%.2f m");
    ImGui::DragFloat("雑魚の航跡の最低速度", &s.mobWakeMinSpeed, 0.05f, 0.0f, 5.0f, "%.2f m/s");
    ImGui::DragFloat("着地", &s.landStrength, 0.005f, 0.0f, 1.0f, "%.3f m");
    ImGui::DragFloat("着地の半径", &s.landRadius, 0.01f, 0.1f, 3.0f, "%.2f m");
    ImGui::DragFloat("雨粒の数", &s.rainRate, 0.05f, 0.0f, 20.0f, "%.2f / m^2 s");
    ImGui::DragFloat("雨粒の強さ", &s.rainStrength, 0.001f, 0.0f, 0.2f, "%.3f m");
    ImGui::DragFloat("爆発", &s.blastStrength, 0.005f, 0.0f, 1.0f, "%.3f m");
    ImGui::DragFloat("その他の範囲攻撃", &s.areaStrength, 0.005f, 0.0f, 1.0f, "%.3f m");
    if (ImGui::Button("水面を静める")) ClearRipples();
}
