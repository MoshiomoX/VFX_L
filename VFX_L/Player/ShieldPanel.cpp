// ============================================================
// ShieldPanel.cpp
// ============================================================
#include "Player/ShieldPanel.h"
#include "Player/ShieldComponent.h"
#include "Player/PlayerStateSystem.h"
#include "imgui.h"

void ShieldPanel::Draw(Registry& reg, Entity player)
{
    if (!reg.IsValid(player) || !reg.Has<ShieldComponent>(player)) return;
    auto& sh = reg.Get<ShieldComponent>(player);

    char buf[64];
    sprintf_s(buf, "シールド %.0f / %.0f", sh.current, sh.max);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
    ImGui::ProgressBar((sh.max > 0.0f) ? sh.current / sh.max : 0.0f, ImVec2(-1, 0), buf);
    ImGui::PopStyleColor();

    if (!ImGui::TreeNode("シールド"))
        return;
    ImGui::DragFloat("シールドの最大値", &sh.max, 1.0f, 0.0f, 5000.0f);
    ImGui::DragFloat("シールドの現在値", &sh.current, 1.0f, 0.0f, sh.max);
    ImGui::DragFloat("回復開始までの遅延 (s)", &sh.rechargeDelay, 0.05f, 0.0f, 30.0f);
    ImGui::DragFloat("満タンまでの時間 (s)", &sh.refillTime, 0.05f, 0.0f, 30.0f);
    if (sh.Full())            ImGui::Text("満タン");
    else if (sh.Recharging()) ImGui::Text("回復中");
    else                      ImGui::Text("回復待ち %.1f s", sh.rechargeDelay - sh.sinceHit);
    ImGui::Text("被弾から %.1f s   被弾 %u   破壊 %u", sh.sinceHit, sh.hits, sh.breaks);
    // 被弾の窓口と同じ経路で当てる（無敵時間中は弾かれる）
    if (ImGui::Button("10 ダメージ##shield")) PlayerStateSystem::TryApplyHit(reg, player, 10.0f);
    ImGui::SameLine();
    if (ImGui::Button("1000 ダメージ##shield")) PlayerStateSystem::TryApplyHit(reg, player, 1000.0f);
    ImGui::SameLine();
    if (ImGui::Button("満タンにする##shield")) sh.current = sh.max;
    ImGui::TreePop();
}
