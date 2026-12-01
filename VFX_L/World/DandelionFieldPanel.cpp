// ============================================================
// DandelionFieldPanel.cpp
// DandelionField の ImGui（戦闘シーンのパネル「Dandelions (wind)」）
// ============================================================
#include "World/DandelionField.h"

#include <imgui.h>

void DandelionField::DrawImGui()
{
    if (!ImGui::CollapsingHeader("タンポポ (風)")) return;
    auto& s = m_Settings;
    ImGui::Text(m_Active ? "このステージに生えている (草原)" : "このステージにはない (草原のみ)");
    ImGui::Checkbox("有効##dl", &s.enabled);
    ImGui::SliderInt("格子の一辺の数", &s.side, 16, 160);
    ImGui::SliderInt("1 本あたりの種の数", &s.seedsPer, 1, 24);
    bool replace = false;
    replace |= ImGui::SliderFloat("表示範囲 (半分, m)##dl", &s.window, 8.0f, 60.0f);
    replace |= ImGui::SliderFloat("群生地内の密度", &s.density, 0.0f, 1.0f);
    replace |= ImGui::SliderFloat("群生地のサイズ (m)", &s.patchScale, 2.0f, 60.0f);
    replace |= ImGui::SliderFloat("群生地の割合", &s.patchCover, 0.0f, 1.0f);
    ImGui::DragFloatRange2("茎の高さ (m)", &s.stemMin, &s.stemMax, 0.01f, 0.1f, 2.0f);
    ImGui::SliderFloat("綿毛の半径 (m)", &s.puffRadius, 0.02f, 0.4f);
    ImGui::SliderFloat("種のサイズ (m)", &s.seedSize, 0.01f, 0.2f);
    ImGui::SliderFloat("サイズの倍率##dl", &s.sizeMul, 0.3f, 3.0f);
    ImGui::SeparatorText("綿毛が飛ぶ条件");
    ImGui::SliderFloat("天気の風 (m/s)", &s.releaseWind, 0.5f, 10.0f);
    ImGui::SliderFloat("局所風 (m/s)", &s.releaseLocal, 0.2f, 10.0f);
    ImGui::SliderFloat("踏みつけ (0..1)", &s.releaseTrample, 0.05f, 1.0f);
    ImGui::SliderFloat("プレイヤーが触れる半径 (m)", &s.playerRadius, 0.0f, 4.0f);
    ImGui::SliderFloat("再生までの遅延 (s)", &s.regrowDelay, 0.0f, 60.0f);
    ImGui::SliderFloat("再生にかかる時間 (s)", &s.regrowTime, 0.1f, 10.0f);
    ImGui::SeparatorText("種");
    ImGui::SliderFloat("空気抵抗 (1/s)##dl", &s.seedDrag, 0.1f, 8.0f);
    ImGui::SliderFloat("重力##dl", &s.seedGravity, 0.0f, 5.0f);
    ImGui::DragFloatRange2("寿命 (s)##dl", &s.seedLifeMin, &s.seedLifeMax, 0.1f, 0.5f, 20.0f);
    ImGui::SliderFloat("上昇気流の倍率##dl", &s.seedLift, 0.0f, 4.0f);
    ImGui::SliderFloat("茎の曲がり / (m/s)", &s.bendGain, 0.0f, 0.3f);
    replace |= ImGui::ColorEdit3("茎の色##dl", &s.stemColor.x);
    ImGui::ColorEdit3("綿毛の色##dl", &s.puffColor.x);
    if (ImGui::Button("すべて植え直す##dl") || replace)
        m_ResetPending = true;
}
