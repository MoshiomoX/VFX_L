// ============================================================
// EliteAttacksPanel.cpp
// Enemies パネルの「Elites (stage)」：面の固定エリートを出す・型毎の調整値・アフィックスの調整値・数え
// ============================================================
#include "Enemy/Elite/EliteAttacks.h"
#include "imgui.h"

namespace
{
    const char* TypeLabel(EliteType t)
    {
        static const char* kNames[] = { "大斧の戦鬼", "森の弓手", "砂塵の騎兵", "炎砂の術師", "影の剣士", "呪いの司書" };
        return ((int)t < (int)EliteType::Count) ? kNames[(int)t] : "?";
    }
}

void EliteAttacks::DrawImGui(int& spawn, uint32_t& spawnAffixes)
{
    spawn = -1;
    if (!ImGui::TreeNode("エリート (ステージ)")) return;

    ImGui::Text("A = %s   B = %s   生存 %d   玉 %d   矢 %d   雷 %d",
        TypeLabel(m_TypeA), TypeLabel(m_TypeB), (int)m_Elites.size(), (int)m_Orbs.size(), (int)m_Arrows.size(), (int)m_Strikes.size());
    ImGui::Text("技 %d  瞬間移動 %d  盾の破壊 %d  狂暴化 %d", m_Stats.moves, m_Stats.teleports, m_Stats.shieldBreaks, m_Stats.enrages);

    static bool affix[kEliteAffixCount] = {};
    const char* affixLabels[kEliteAffixCount] = { "疾風", "鉄壁", "雷光", "狂暴" };
    for (int b = 0; b < kEliteAffixCount; ++b)
    {
        if (b > 0) ImGui::SameLine();
        ImGui::Checkbox(affixLabels[b], &affix[b]);
    }
    uint32_t mask = 0;
    for (int b = 0; b < kEliteAffixCount; ++b) if (affix[b]) mask |= 1u << b;
    if (ImGui::Button("エリート A を出す")) { spawn = 0; spawnAffixes = mask; }
    ImGui::SameLine();
    if (ImGui::Button("エリート B を出す")) { spawn = 1; spawnAffixes = mask; }
    ImGui::SameLine();
    if (ImGui::Button("今すぐ技を出す")) DebugReady();

    for (int t = 0; t < (int)EliteType::Count; ++t)
    {
        ImGui::PushID(t);
        if (ImGui::TreeNode(TypeLabel((EliteType)t)))
        {
            TypeTuning& tt = tune[t];
            ImGui::DragFloat("HP x", &tt.hpMul, 0.01f, 0.1f, 10.0f);
            ImGui::DragFloat("歩く速さ", &tt.speed, 0.05f, 0.0f, 12.0f);
            ImGui::DragFloat("体のスケール", &tt.scale, 0.01f, 0.5f, 4.0f);
            ImGui::DragFloat("技を始める距離", &tt.trigger, 0.1f, 0.0f, 40.0f);
            ImGui::DragFloat("予備動作 (s)", &tt.windup, 0.01f, 0.05f, 5.0f);
            ImGui::DragFloat("技の持続 (s)", &tt.active, 0.01f, 0.0f, 5.0f);
            ImGui::DragFloat("硬直 (s)", &tt.recover, 0.01f, 0.0f, 5.0f);
            ImGui::DragFloat("クールダウン (s)", &tt.cooldown, 0.05f, 0.5f, 30.0f);
            ImGui::DragFloat("ダメージ", &tt.damage, 0.5f, 0.0f, 500.0f);
            ImGui::DragFloat("半径 / 長さ", &tt.radius, 0.05f, 0.1f, 40.0f);
            ImGui::DragFloat("幅 / 半角", &tt.width, 0.05f, 0.0f, 90.0f);
            ImGui::DragFloat("速度 (突進 / 矢 / 玉 / 旋回)", &tt.speedMove, 0.1f, 0.0f, 100.0f);
            ImGui::DragInt("数", &tt.count, 1, 0, 9);
            ImGui::DragFloat("広がり (deg)", &tt.spreadDeg, 0.1f, 0.0f, 60.0f);
            ImGui::DragFloat("型ごとの追加値", &tt.extra, 0.01f, 0.0f, 10.0f);
            ImGui::DragFloatRange2("保つ距離 (遠距離型)", &tt.keepMin, &tt.keepMax, 0.1f, 0.0f, 30.0f);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    if (ImGui::TreeNode("アフィックス"))
    {
        ImGui::DragFloat("アフィックス 1 個ごとの HP 加算", &affixHpMul, 0.01f, 0.0f, 2.0f);
        ImGui::DragFloat("鉄壁: 盾が割れる HP 割合", &shieldBreakRatio, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat("雷光: 間隔", &thunderInterval, 0.05f, 0.5f, 20.0f);
        ImGui::DragInt("雷光: 本数", &thunderCount, 1, 1, 12);
        ImGui::DragFloat("雷光: 予兆 (s)", &thunderWarn, 0.01f, 0.1f, 3.0f);
        ImGui::DragFloat("雷光: 半径", &thunderRadius, 0.01f, 0.2f, 5.0f);
        ImGui::DragFloat("雷光: 散らばり", &thunderSpread, 0.05f, 0.5f, 20.0f);
        ImGui::DragFloat("雷光: ダメージ", &thunderDamage, 0.5f, 0.0f, 200.0f);
        ImGui::DragFloat("狂暴: 発動する HP 割合", &enrageRatio, 0.01f, 0.0f, 1.0f);
        ImGui::DragFloat("狂暴: クールダウン x", &enrageCooldownMul, 0.01f, 0.1f, 1.0f);
        ImGui::DragFloat("玉の寿命", &orbLife, 0.05f, 0.5f, 20.0f);
        ImGui::DragFloat("玉の旋回 (deg/s)", &orbTurnDeg, 1.0f, 0.0f, 720.0f);
        ImGui::DragFloat("玉の当たり半径", &orbHitRadius, 0.01f, 0.1f, 4.0f);
        ImGui::TreePop();
    }
    ImGui::TreePop();
}
