// ============================================================
// MobSpawnerKinds.cpp
// 突撃兵・盾兵などの湧きの割合と、Enemies パネルの段（突撃兵・盾兵・凍結の GPU 定数）。
// 新しい種類の分はこちらに置く
// ============================================================
#include "Enemy/Spawn/MobSpawner.h"
#include "Swarm/SwarmKindProps.h"
#include "Swarm/SwarmGroundMarks.h"
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmWindSources.h"
#include "Swarm/SwarmGroundEmit.h"
#include "imgui.h"

// 面毎の割合（start 前は 0、rampEnd まで直線、以降そのまま）
float MobSpawner::KindRamp::At(float runTime) const
{
    if (runTime < start) return 0.0f;
    const float span = (std::max)(1.0f, rampEnd - start);
    const float t = (std::min)(1.0f, (runTime - start) / span);
    return ratioStart + (ratioEnd - ratioStart) * t;
}

void MobSpawner::DrawChargerShieldImGui(SwarmSystem& swarm)
{
    auto& bomb = swarm.GetKindParams();
    auto drawRamp = [](const char* label, KindRamp& r)
        {
            ImGui::PushID(label);
            ImGui::DragFloat("出現開始 (s)", &r.start, 5.0f, 0.0f, 1.0e9f);
            ImGui::DragFloat("割合 (開始時)", &r.ratioStart, 0.01f, 0.0f, 1.0f);
            ImGui::DragFloat("割合 (増加後)", &r.ratioEnd, 0.01f, 0.0f, 1.0f);
            ImGui::DragFloat("増加終了 (s)", &r.rampEnd, 5.0f, 0.0f, 3600.0f);
            ImGui::PopID();
        };

    // ---- 突撃兵：溜め（予告の帯）→ 突進 → 息切れ ----
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1), "突撃兵 (GPU)");
    ImGui::Text("現在の割合 %.2f", m_ChargerRatio);
    drawRamp("charger", chargerMix);
    ImGui::DragFloat("突撃兵 HP", &m_ChargerHp, 1.0f, 1.0f, 2000.0f);
    ImGui::DragFloat("突撃兵の速度", &m_ChargerSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("突撃兵のスケール", &bomb.chargerScale, 0.01f, 0.2f, 3.0f);
    ImGui::DragFloat("突撃兵のダメージ倍率", &bomb.chargerDamageMul, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("突撃兵の突進ダメージ倍率", &bomb.chargerDashDamageMul, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("突撃兵の経験値倍率", &bomb.chargerExpMul, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat("突進の予備動作 (s)##Wind-up (s)", &bomb.chargerWindup, 0.05f, 0.1f, 5.0f);
    ImGui::DragFloat("突進速度##Dash Speed", &bomb.chargerDashSpeed, 0.5f, 1.0f, 60.0f);
    ImGui::DragFloat("突進距離##Dash Distance", &bomb.chargerDashDist, 0.5f, 1.0f, 60.0f);
    ImGui::DragFloat("突進後の硬直 (s)##Recover (s)", &bomb.chargerRecover, 0.05f, 0.0f, 5.0f);
    ImGui::DragFloat("突進のクールダウン (s)##Cooldown (s)", &bomb.chargerCooldown, 0.1f, 0.0f, 30.0f);
    ImGui::DragFloat("突進する距離 最小 (m)##Trigger Min (m)", &bomb.chargerMinDist, 0.5f, 0.0f, 60.0f);
    ImGui::DragFloat("突進する距離 最大 (m)##Trigger Max (m)", &bomb.chargerMaxDist, 0.5f, 0.0f, 60.0f);
    ImGui::DragFloat("予備動作中の発光##Wind-up Glow", &bomb.chargerGlow, 0.1f, 1.0f, 10.0f);
    auto& line = swarm.GroundMarks().chargeLine;   // 予告の帯（色は straight alpha）
    ImGui::Checkbox("突進の予兆の帯##Dash Band", &line.enabled);
    ImGui::DragFloat("帯の縁の幅##Band Edge Width", &line.edgeWidth, 0.005f, 0.0f, 0.5f);
    ImGui::DragFloat("帯の浮き##Band Lift", &line.lift, 0.005f, 0.0f, 0.3f);
    ImGui::ColorEdit4("帯の塗り##Band Fill", &line.fill.x);
    ImGui::ColorEdit4("帯の縁##Band Edge", &line.edge.x);
    ImGui::ColorEdit4("帯の背景##Band Back", &line.back.x);
    if (ImGui::Button("近くに突撃兵を 5 体出す")) QueueDebugChargers(5);
    ImGui::Separator();

    // ---- 盾兵：1 発毎に装甲を引く + 身体の前の塔の盾 ----
    ImGui::TextColored(ImVec4(0.5f, 0.7f, 1.0f, 1), "盾兵 (GPU)");
    ImGui::Text("現在の割合 %.2f", m_ShieldRatio);
    drawRamp("shield", shieldMix);
    ImGui::DragFloat("盾兵 HP", &m_ShieldHp, 1.0f, 1.0f, 2000.0f);
    ImGui::DragFloat("盾兵の速度", &m_ShieldSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("盾兵のスケール", &bomb.shieldScale, 0.01f, 0.2f, 3.0f);
    ImGui::DragFloat("盾兵のダメージ倍率", &bomb.shieldDamageMul, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("盾兵の経験値倍率", &bomb.shieldExpMul, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat("装甲 (1 発毎)##Armor (per hit)", &bomb.shieldArmor, 0.5f, 0.0f, 100.0f);
    ImGui::SliderFloat("最低ダメージの割合##Min Damage Fraction", &bomb.shieldMinFrac, 0.0f, 1.0f, "%.2f");
    auto& look = swarm.KindProps().shieldLook;
    ImGui::Checkbox("盾のメッシュを表示##Show Shield Mesh", &look.enabled);
    ImGui::DragFloat("盾の高さ (m)##Mesh Height (m)", &look.height, 0.01f, 0.1f, 4.0f);
    ImGui::DragFloat3("盾を持つ位置 (右/上/前)##Hold (right/up/fwd)", &look.hold.x, 0.01f, -2.0f, 3.0f);
    ImGui::DragFloat("盾のヨー (deg)##Mesh Yaw (deg)", &look.yawDeg, 1.0f, -180.0f, 180.0f);
    ImGui::DragFloat("歩くときの上下揺れ (m)##Walk Bob (m)", &look.bob, 0.005f, 0.0f, 0.3f);
    ImGui::ColorEdit3("盾の色味##Shield Tint", &look.tint.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    if (ImGui::Button("近くに盾兵を 5 体出す")) QueueDebugShields(5);
    ImGui::Separator();

    // ---- トゲ玉：厚くて遅い、触れたプレイヤーを弾き飛ばす（砂漠）----
    ImGui::TextColored(ImVec4(0.85f, 0.7f, 0.4f, 1), "トゲ玉 (GPU)");
    ImGui::Text("現在の割合 %.2f", m_SpikeBallRatio);
    drawRamp("spikeball", spikeBallMix);
    ImGui::DragFloat("トゲ玉 HP", &m_SpikeBallHp, 1.0f, 1.0f, 5000.0f);
    ImGui::DragFloat("トゲ玉の速度", &m_SpikeBallSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("トゲ玉のスケール", &bomb.spikeBallScale, 0.01f, 0.2f, 4.0f);
    ImGui::DragFloat("トゲ玉のダメージ倍率", &bomb.spikeBallDamageMul, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("トゲ玉の経験値倍率", &bomb.spikeBallExpMul, 0.05f, 0.0f, 20.0f);
    auto& ball = swarm.KindProps().spikeBallLook;
    ImGui::Checkbox("トゲ玉のメッシュを表示##Show Spike Ball Mesh", &ball.enabled);
    ImGui::DragFloat("トゲ玉の半径 (m)##Ball Radius (m)", &ball.radius, 0.01f, 0.1f, 3.0f);
    ImGui::DragFloat("転がる速さ##Roll Rate", &ball.rollRate, 0.05f, 0.0f, 5.0f);
    ImGui::ColorEdit3("トゲ玉の色味##Ball Tint", &ball.tint.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    if (ImGui::Button("近くにトゲ玉を 5 体出す")) QueueDebugSpikeBalls(5);
    ImGui::Separator();

    // ---- 砂潜り：砂の下を寄って来て、足元で顔を出して噛み、また潜る（砂漠）----
    ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.45f, 1), "砂潜り (GPU)");
    ImGui::Text("現在の割合 %.2f", m_BurrowerRatio);
    drawRamp("burrower", burrowerMix);
    ImGui::DragFloat("砂潜り HP", &m_BurrowerHp, 1.0f, 1.0f, 5000.0f);
    ImGui::DragFloat("砂潜りの速度", &m_BurrowerSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("砂潜りのスケール", &bomb.burrowScale, 0.01f, 0.2f, 4.0f);
    ImGui::DragFloat("砂潜りのダメージ倍率", &bomb.burrowDamageMul, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("砂潜りの経験値倍率", &bomb.burrowExpMul, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat("顔を出す距離 (m)##Surface Dist (m)", &bomb.burrowSurfaceDist, 0.1f, 0.5f, 20.0f);
    ImGui::DragFloat("地上に出ている時間 (s)##Surface Time (s)", &bomb.burrowSurfaceTime, 0.1f, 0.3f, 20.0f);
    ImGui::DragFloat("潜っている最短時間 (s)##Min Buried (s)", &bomb.burrowMinBuried, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("潜行中の速度倍率##Buried Speed x", &bomb.burrowBuriedSpeedMul, 0.05f, 0.0f, 5.0f);
    ImGui::DragFloat("地上での速度倍率##Surfaced Speed x", &bomb.burrowSurfaceSpeedMul, 0.05f, 0.0f, 5.0f);
    ImGui::DragFloat("噛みつきの半径 (m)##Bite Radius (m)", &bomb.burrowBiteRadius, 0.1f, 0.3f, 10.0f);
    ImGui::DragFloat("噛みつきの遅延 (s)##Bite Delay (s)", &bomb.burrowBiteDelay, 0.05f, 0.0f, 3.0f);
    auto& mound = swarm.KindProps().moundLook;
    ImGui::Checkbox("砂の盛り上がりを表示##Show Mound", &mound.enabled);
    ImGui::DragFloat("盛り上がりの半径 (m)##Mound Radius (m)", &mound.radius, 0.01f, 0.1f, 3.0f);
    ImGui::DragFloat("盛り上がりの高さ (m)##Mound Height (m)", &mound.height, 0.01f, 0.02f, 2.0f);
    ImGui::DragFloat("盛り上がりの上下揺れ (m)##Mound Bob (m)", &mound.bob, 0.005f, 0.0f, 0.5f);
    ImGui::ColorEdit3("盛り上がりの色味##Mound Tint", &mound.tint.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    if (ImGui::Button("近くに砂潜りを 5 体出す")) QueueDebugBurrowers(5);
    ImGui::Separator();

    // ---- 砂嵐の術師：距離を取って立ち、溜めて砂旋（敵の弾 = kEnemyKindTornado）を放つ（砂漠）----
    ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.45f, 1), "砂嵐の術師 (GPU)");
    ImGui::Text("現在の割合 %.2f   砂旋 %u", m_SandMageRatio, m_TornadoesSpawned);
    drawRamp("sandmage", sandMageMix);
    ImGui::DragFloat("砂嵐の術師 HP", &m_SandMageHp, 1.0f, 1.0f, 5000.0f);
    ImGui::DragFloat("砂嵐の術師の速度", &m_SandMageSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("砂嵐の術師のスケール", &bomb.sandMageScale, 0.01f, 0.2f, 4.0f);
    ImGui::DragFloat("砂嵐の術師の経験値倍率", &bomb.sandMageExpMul, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat("保つ距離 最小 (m)##Keep Min (m)", &bomb.sandMageKeepMin, 0.1f, 0.0f, 30.0f);
    ImGui::DragFloat("保つ距離 最大 (m)##Keep Max (m)", &bomb.sandMageKeepMax, 0.1f, 0.0f, 40.0f);
    ImGui::DragFloat("詠唱する距離 (m)##Cast Range (m)", &bomb.sandMageCastRange, 0.1f, 1.0f, 50.0f);
    ImGui::DragFloat("詠唱の予備動作 (s)##Windup (s)", &bomb.sandMageWindup, 0.05f, 0.1f, 5.0f);
    ImGui::DragFloat("詠唱のクールダウン (s)##Cast Cooldown (s)", &bomb.sandMageCooldown, 0.1f, 0.5f, 30.0f);
    ImGui::DragFloat("砂旋の速度 (m/s)", &tornadoSpeed, 0.1f, 0.5f, 20.0f);
    ImGui::DragFloat("砂旋の寿命 (s)", &bomb.tornadoLife, 0.1f, 0.3f, 20.0f);
    ImGui::DragFloat("砂旋のスケール", &bomb.tornadoScale, 0.05f, 0.2f, 5.0f);
    ImGui::DragFloat("砂旋のダメージ倍率", &bomb.tornadoDamageMul, 0.05f, 0.0f, 5.0f);
    auto& torDust = swarm.GroundEmit().tornadoDust;
    auto& torWind = swarm.Wind().tornado;
    ImGui::TextDisabled("砂旋の本体 = CPU のエフェクト (SandTornadoFx)、GPU = 足元の砂煙 + 風源");
    ImGui::DragFloat("砂旋が育つ時間 (s)", &torWind.growTime, 0.05f, 0.05f, 2.0f);
    ImGui::Checkbox("砂旋の砂煙", &torDust.enabled);
    ImGui::Checkbox("砂旋を風源にする (草 / 破片 / パーティクル)", &torWind.enabled);
    ImGui::DragFloat("砂旋の風の半径倍率", &torWind.radiusMul, 0.1f, 1.0f, 30.0f);
    ImGui::SetItemTooltip("風が届く範囲 = 当たり半径 x この値");
    ImGui::DragFloat("砂旋の風の旋回 (m/s)", &torWind.swirl, 0.1f, 0.0f, 30.0f);
    ImGui::DragFloat("砂旋の上昇気流 (m/s)", &torWind.updraft, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("砂旋の吸い込み (m/s)", &torWind.inflow, 0.1f, 0.0f, 10.0f);
    ImGui::DragFloat("砂旋の砂煙の放出倍率", &torDust.rate, 0.05f, 0.0f, 5.0f);
    ImGui::DragFloat("砂旋の砂煙の旋回 (m/s)", &torDust.swirl, 0.1f, 0.0f, 20.0f);
    if (ImGui::Button("近くに砂嵐の術師を 5 体出す")) QueueDebugSandMages(5);
    ImGui::Separator();

    // ---- 突撃爆弾兵：プレイヤーが近づくと点火して突っ込み、触れた瞬間に爆発。点火中は無敵 ----
    ImGui::TextColored(ImVec4(0.75f, 0.75f, 0.85f, 1), "突撃爆弾兵 (GPU)");
    ImGui::Text("現在の割合 %.2f", m_DashBomberRatio);
    drawRamp("dashbomber", dashBomberMix);
    ImGui::DragFloat("突撃爆弾兵 HP", &m_DashBomberHp, 1.0f, 1.0f, 5000.0f);
    ImGui::DragFloat("突撃爆弾兵の速度", &m_DashBomberSpeed, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("突撃爆弾兵のスケール", &bomb.dashBomberScale, 0.01f, 0.2f, 4.0f);
    ImGui::DragFloat("突撃爆弾兵の経験値倍率", &bomb.dashBomberExpMul, 0.05f, 0.0f, 20.0f);
    ImGui::DragFloat("点火する距離 (m)##Trigger Range (m)", &bomb.dashBomberTrigger, 0.1f, 1.0f, 40.0f);
    ImGui::DragFloat("突撃前の予備動作 (s)##Dash Windup (s)", &bomb.dashBomberWindup, 0.05f, 0.0f, 5.0f);
    ImGui::DragFloat("予備動作後の導火線 (s)##Dash Fuse after windup (s)", &bomb.dashBomberFuse, 0.05f, 0.2f, 10.0f);
    ImGui::DragFloat("突撃の速度 (m/s)##Dash Speed (m/s)", &bomb.dashBomberDashSpeed, 0.1f, 1.0f, 40.0f);
    ImGui::DragFloat("突撃爆弾兵の爆発半径 (m)##Dash Blast Radius (m)", &bomb.dashBomberBlastRadius, 0.05f, 0.5f, 10.0f);
    ImGui::DragFloat("突撃爆弾兵の爆発ダメージ倍率##Dash Blast Damage x", &bomb.dashBomberDamageMul, 0.05f, 0.0f, 10.0f);
    if (ImGui::Button("近くに突撃爆弾兵を 5 体出す")) QueueDebugDashBombers(5);
    ImGui::Separator();

    // ---- 凍結（アイスランス）----
    ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 1), "凍結 (GPU)");
    ImGui::DragFloat("エリート / ボスの凍結倍率##Elite / Boss Freeze x", &bomb.freezeBigMul, 0.05f, 0.0f, 1.0f);
    ImGui::DragFloat("再凍結しない時間 (s)##Re-freeze Immunity (s)", &bomb.freezeImmunity, 0.1f, 0.0f, 20.0f);
    ImGui::DragFloat("凍結中の体の色味##Frozen Body Tint", &bomb.freezeTint, 0.05f, 0.0f, 2.0f);
    auto& ice = swarm.KindProps().iceLook;
    ImGui::Checkbox("氷のメッシュを表示##Show Ice Mesh", &ice.enabled);
    ImGui::DragFloat("氷の高さ (m)##Ice Height (m)", &ice.height, 0.01f, 0.1f, 4.0f);
    ImGui::DragFloat("氷の広がり (m)##Ice Spread (m)", &ice.spread, 0.01f, 0.0f, 2.0f);
    ImGui::DragFloat("氷の沈み込み (m)##Ice Sink (m)", &ice.sink, 0.01f, -1.0f, 1.0f);
    ImGui::ColorEdit3("氷の色##Ice Color", &ice.color.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    ImGui::SliderFloat("氷の不透明度##Ice Alpha", &ice.alpha, 0.0f, 1.0f, "%.2f");
    ImGui::Separator();
}
