// ============================================================
// CollisionTestSceneWorldPanels.cpp
// CollisionTestScene: ImGui panels (Swarm (GPU) / Terrain)
// ============================================================
#include "Scene/CollisionTestScene.h"
#include "Swarm/SwarmGroundMarks.h"
#include "Swarm/SwarmEnemyOverlay.h"
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmWindSources.h"
#include "Swarm/SwarmOrbLooks.h"
#include "Swarm/SwarmCorpses.h"
#include "Audio/AudioSystem.h"
#include "Graphics/Renderer/TerrainSurface.h"
#include "Component/TransformComponent.h"
#include "Component/ClothChainComponent.h"
#include "Component/ColliderComponent.h"
#include "Component/RigidbodyComponent.h"
#include "Component/SkinnedAnimComponent.h"
#include "Component/HealthComponent.h"
#include "Component/ManaComponent.h"
#include "Component/WandComponent.h"
#include "Component/InteractableComponent.h"
#include "Component/ModelComponent.h"
#include "Manager/ResourceManager.h"
#include "Graphics/Model/Model.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Player/PlayerStatsComponent.h"
#include "Player/PlayerStateComponent.h"
#include "Player/PlayerFactory.h"
#include "Player/LevelComponent.h"
#include "Player/WalletComponent.h"
#include "ECS/View.h"
#include "Item/ItemDatabase.h"
#include "Item/BackpackLogic.h"
#include "Component/BackpackComponent.h"
#include "Component/SpellbookComponent.h"
#include "Item/ItemTypes.h"
#include "Item/ItemInfo.h"
#include "UI/LevelUpSystem.h"
#include "Swarm/AreaProfile.h"
#include "World/TerrainGenerator.h"
#include "VFX_Editor/VFXId.h"
#include "Debug/DebugManager.h"
#include "Debug/FrameProfiler.h"
#include "Core/Application.h"
#include "imgui.h"

void CollisionTestScene::DrawSwarmPanel()
{
    // ============================================================
    // GPU 側 gameplay（Swarm）
    // 位置や HP は GPU 上にしか無い。読めるのは counter だけ
    // ============================================================
    if (ImGui::CollapsingHeader("雑魚の群れ (GPU)##Swarm (GPU)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const auto& c = m_Swarm->GetCounters();

        ImGui::Text("最寄りの敵 : 距離 %.2f  位置 %.1f %.1f %.1f  キー %08X",
            c.aimDist, c.aimPos[0], c.aimPos[1], c.aimPos[2], c.aimKey);
        const auto& aim = m_WeaponSystem.GetAimDebug();
        ImGui::Text("照準       : %s  %s  射程 %.1f",
            aim.hasTarget ? "ターゲットあり" : "なし", aim.targetIsGpu ? "GPU" : "CPU", aim.range);

        ImGui::Text("生存中の弾   : %u", c.aliveProjectiles);
        ImGui::Text("生存中の敵   : %u", c.aliveEnemies);
        ImGui::Text("撃破数 (累計): %u", c.killCount);
        ImGui::Text("出現待ち     : 弾 %d   敵 %d",
            m_Swarm->GetPendingProjSpawns(), m_Swarm->GetPendingEnemySpawns());
        ImGui::Text("サブステップ : %d   フラッシュ %.4f ms",
            m_Swarm->GetLastSubSteps(), m_Swarm->GetFlushMs());

        // ---- 雑魚の頭上の HP バー（見た目の調整）----
        if (ImGui::TreeNode("HP バー##HP Bars"))
        {
            auto& bar = m_Swarm->EnemyOverlay().hpBar;
            ImGui::Checkbox("表示", &bar.enabled);
            ImGui::DragFloat("幅 (m)", &bar.width, 0.01f, 0.1f, 5.0f);
            ImGui::DragFloat("高さ (m)", &bar.height, 0.005f, 0.02f, 1.0f);
            ImGui::DragFloat("オフセット (m)", &bar.offset, 0.01f, 0.0f, 5.0f);
            ImGui::DragFloat("枠の太さ (m)", &bar.border, 0.001f, 0.0f, 0.1f);
            ImGui::ColorEdit4("ゲージの色", &bar.fill.x);
            ImGui::ColorEdit4("背景の色", &bar.back.x);
            ImGui::ColorEdit4("枠の色", &bar.edge.x);
            ImGui::TreePop();
        }

        // ---- 遠くの雑魚の LOD ----
        if (ImGui::TreeNode("LOD (遠くの雑魚)##LOD (far mobs)"))
        {
            ImGui::Checkbox("有効##lod", &m_Swarm->lod.enabled);
            ImGui::DragFloat("距離 (m)##lod", &m_Swarm->lod.distance, 0.5f, 0.0f, 200.0f);
            if (m_Swarm->HasLod())
                ImGui::Text("近く: パーツ毎に %u 回描画 / 遠く: 1 回描画, %u 三角形",
                    m_Swarm->LodPartDraws(), m_Swarm->LodMergedIndexCount() / 3);
            else
                ImGui::TextDisabled("未作成");
            ImGui::TreePop();
        }

        // ---- 雑魚の足元の丸い影（太陽のシャドウマップには入れない代わり）----
        if (ImGui::TreeNode("足元の丸影##Blob Shadows"))
        {
            auto& blob = m_Swarm->EnemyOverlay().blobShadow;
            ImGui::Checkbox("有効##blob", &blob.enabled);
            ImGui::DragFloat("半径 (m)##blob", &blob.radius, 0.01f, 0.1f, 3.0f);
            ImGui::SliderFloat("濃さ##blob", &blob.strength, 0.0f, 1.0f);
            ImGui::SliderFloat("ぼかし##blob", &blob.softness, 0.0f, 1.0f);
            ImGui::DragFloat("浮かせる量 (m)##blob", &blob.lift, 0.005f, 0.0f, 0.3f);
            ImGui::DragFloat("高さの上限 (m)##blob", &blob.clamp, 0.01f, 0.0f, 2.0f);
            ImGui::TreePop();
        }

        // ---- ダメージの数字（GPU 側のまとめ方。見た目は GameUI の Damage Numbers）----
        if (ImGui::TreeNode("ダメージ数字 (GPU)##Damage Text (GPU)"))
        {
            ImGui::Checkbox("有効##dtx", &m_Swarm->damageText.enabled);
            ImGui::DragFloat("まとめる時間 (s)", &m_Swarm->damageText.merge, 0.01f, 0.0f, 1.0f);
            ImGui::DragFloat("毒をまとめる時間 (s)", &m_Swarm->damageText.poisonMerge, 0.01f, 0.0f, 3.0f);
            ImGui::TreePop();
        }
        // ---- 死んだ敵の砕け散り ----
        if (ImGui::TreeNode("死亡時の砕け散り##Death Shatter"))
        {
            auto& cs = m_Swarm->Corpses().style;
            ImGui::Checkbox("有効##corpse", &cs.enabled);
            ImGui::DragFloat("寿命 (s)##corpse", &cs.life, 0.01f, 0.1f, 5.0f);
            ImGui::DragFloat("飛び散る速さ (m/s)##corpse", &cs.fling, 0.05f, 0.0f, 20.0f);
            ImGui::DragFloat("上向きの速さ (m/s)##corpse", &cs.up, 0.05f, 0.0f, 20.0f);
            ImGui::DragFloat("重力##corpse", &cs.gravity, 0.1f, 0.1f, 60.0f);
            ImGui::DragFloat("回転 (rad/s)##corpse", &cs.spin, 0.1f, 0.0f, 40.0f);
            ImGui::SliderFloat("跳ね返り##corpse", &cs.bounce, 0.0f, 1.0f);
            ImGui::DragFloat("フラッシュ##corpse", &cs.flash, 0.05f, 1.0f, 10.0f);
            ImGui::DragFloat("フラッシュ時間 (s)##corpse", &cs.flashTime, 0.005f, 0.0f, 0.5f);
            ImGui::SliderFloat("縮み始め##corpse", &cs.shrinkStart, 0.0f, 1.0f);
            ImGui::TextDisabled("土煙: 範囲攻撃 #%u (AreaData/MobDeath.json, VFXData/MobDeath.json)", cs.deathArea);
            ImGui::TreePop();
        }

        // ---- 引き寄せの範囲（渦）の風源 ----
        if (ImGui::TreeNode("渦の風 (引き寄せの範囲攻撃)##Vortex Wind (pulling areas)"))
        {
            auto& vw = m_Swarm->Wind().vortex;
            ImGui::Checkbox("有効##vwind", &vw.enabled);
            ImGui::DragFloat("半径の倍率##vwind", &vw.radiusMul, 0.05f, 0.5f, 5.0f);
            ImGui::DragFloat("旋回 (m/s)##vwind", &vw.swirl, 0.1f, 0.0f, 30.0f);
            ImGui::DragFloat("上昇気流 (m/s)##vwind", &vw.updraft, 0.1f, 0.0f, 10.0f);
            ImGui::DragFloat("吸い込み (m/s)##vwind", &vw.inflow, 0.1f, 0.0f, 30.0f);
            ImGui::DragFloat("地面の Y##vwind", &vw.groundY, 0.02f, -3.0f, 1.0f);
            ImGui::DragFloat("フェード時間 (s)##vwind", &vw.fadeTime, 0.01f, 0.0f, 2.0f);
            ImGui::TreePop();
        }

        // ---- 液溜まり（Liquid entry。見た目は VFX の json、ここは描くかどうかだけ）----
        ImGui::Checkbox("液溜まり (GPU の範囲攻撃)##Liquids (GPU areas)", &m_Swarm->liquids);
        ImGui::SameLine();
        ImGui::TextDisabled("見た目: 範囲攻撃の VFX json の Liquid entry (F2)");

        // ---- 隕石（DROP の弾）の着弾点の警告の輪 ----
        if (ImGui::TreeNode("隕石の着弾予告の輪##Meteor Ring"))
        {
            auto& ring = m_Swarm->GroundMarks().dropRing;
            ImGui::Checkbox("有効##dropRing", &ring.enabled);
            ImGui::DragFloat("縁の幅##dropRing", &ring.edgeWidth, 0.005f, 0.0f, 0.5f);
            ImGui::DragFloat("浮かせる量##dropRing", &ring.lift, 0.005f, 0.0f, 0.3f);
            ImGui::ColorEdit4("塗りの色##dropRing", &ring.fill.x);
            ImGui::ColorEdit4("縁の色##dropRing", &ring.edge.x);
            ImGui::ColorEdit4("背景の色##dropRing", &ring.back.x);
            ImGui::TreePop();
        }
        // ---- Boss のスラムの警告の輪（BossAttacks が置く）----
        if (ImGui::TreeNode("ボスのスラム予告の輪##Boss Slam Ring"))
        {
            auto& ring = m_Swarm->GroundMarks().warnRing;
            ImGui::Checkbox("有効##warnRing", &ring.enabled);
            ImGui::DragFloat("縁の幅##warnRing", &ring.edgeWidth, 0.005f, 0.0f, 0.5f);
            ImGui::DragFloat("浮かせる量##warnRing", &ring.lift, 0.005f, 0.0f, 0.3f);
            ImGui::ColorEdit4("塗りの色##warnRing", &ring.fill.x);
            ImGui::ColorEdit4("縁の色##warnRing", &ring.edge.x);
            ImGui::ColorEdit4("背景の色##warnRing", &ring.back.x);
            ImGui::TreePop();
        }

        // ---- 経験値オーブの見た目（宝石の動き・光り方・吸い寄せ中の尾）----
        if (ImGui::TreeNode("経験値オーブ##Exp Orbs"))
        {
            auto& ol = m_Swarm->OrbLooks().look;
            ImGui::DragFloat("スケール##orb", &ol.scale, 0.01f, 0.1f, 5.0f);
            ImGui::DragFloat("上下の揺れ幅 (m)", &ol.bobHeight, 0.005f, 0.0f, 1.0f);
            ImGui::DragFloat("上下の揺れの速さ", &ol.bobSpeed, 0.05f, 0.0f, 20.0f);
            ImGui::DragFloat("回転の速さ", &ol.spinSpeed, 0.05f, -20.0f, 20.0f);
            ImGui::DragFloat("脈動の大きさ", &ol.pulseAmount, 0.005f, 0.0f, 0.5f);
            ImGui::DragFloat("脈動の速さ", &ol.pulseSpeed, 0.05f, 0.0f, 30.0f);
            ImGui::ColorEdit3("待機中の色", &ol.idleColor.x, ImGuiColorEditFlags_Float);
            ImGui::ColorEdit3("吸い寄せ中の色", &ol.pullColor.x, ImGuiColorEditFlags_Float);
            ImGui::DragFloat("発光", &ol.emissive, 0.02f, 0.0f, 10.0f);
            ImGui::SliderFloat("カット面の強さ", &ol.facet, 0.0f, 1.0f);
            ImGui::DragFloat("リムの強さ", &ol.rimGain, 0.02f, 0.0f, 10.0f);
            ImGui::DragFloat("リムの鋭さ", &ol.rimPower, 0.05f, 0.1f, 16.0f);
            ImGui::ColorEdit3("リムの色", &ol.rimColor.x, ImGuiColorEditFlags_Float);
            ImGui::DragFloat("きらめきの強さ", &ol.glintGain, 0.02f, 0.0f, 10.0f);
            ImGui::DragFloat("きらめきの鋭さ", &ol.glintPower, 0.5f, 1.0f, 256.0f);
            ImGui::SeparatorText("吸い寄せ中");
            ImGui::DragFloat("最大の吸い寄せ速度", &ol.fullPullSpeed, 0.1f, 0.1f, 50.0f);
            ImGui::DragFloat("最大の傾き (rad)", &ol.tiltMax, 0.02f, 0.0f, 1.6f);
            ImGui::DragFloat("速度あたりの伸び", &ol.stretchPerSpeed, 0.002f, 0.0f, 0.5f);
            ImGui::DragFloat("最大の伸び", &ol.stretchMax, 0.02f, 0.0f, 4.0f);
            ImGui::DragFloat("吸い寄せ中の光", &ol.pullGlow, 0.02f, 0.0f, 10.0f);
            ImGui::Checkbox("トレイル (ExpOrbTrail.json)", &ol.trail);
            ImGui::DragFloat("トレイルが出る最低速度", &ol.trailMinSpeed, 0.1f, 0.0f, 50.0f);
            ImGui::TreePop();
        }

        ImGui::Separator();
        ImGui::TextDisabled("試し撃ち: 生存中の弾が約 100 まで増え、");
        ImGui::TextDisabled("3 秒以内に 0 に戻れば正常。");
        ImGui::Text("要求 %u   ディスパッチ %u   ステップ %u",
            m_Swarm->GetTotalRequested(), m_Swarm->GetTotalDispatched(), m_Swarm->GetTotalSteps());
        // ---- 範囲攻撃の確認：アイテムを持っていなくても、エディタのプロファイルを直接出せる ----
        ImGui::Text("生存中の範囲攻撃 %u   判定中 %u   範囲攻撃のエフェクト %zu",
            c.aliveAreas, c.tickingAreas, m_AreaVFX.GetActiveCount());
        if (AreaProfileDB::Count() > 1)
        {
            m_AreaTestProfile = (std::max)(1, (std::min)(m_AreaTestProfile, AreaProfileDB::Count() - 1));
            if (ImGui::BeginCombo("範囲攻撃のプロファイル##Area Profile", AreaProfileDB::At(m_AreaTestProfile).name.c_str()))
            {
                for (int i = 1; i < AreaProfileDB::Count(); ++i)
                    if (ImGui::Selectable(AreaProfileDB::At(i).name.c_str(), i == m_AreaTestProfile))
                        m_AreaTestProfile = i;
                ImGui::EndCombo();
            }

            const bool hasPlayer = m_Registry.IsValid(m_Player);
            auto castAt = [&](const Vector3& pos, bool atCaster)
                {
                    const AreaProfile& ap = AreaProfileDB::At(m_AreaTestProfile);
                    const Swarm::Area ar = ap.MakeArea(pos, atCaster);
                    m_Swarm->SpawnArea(ar);
                    m_AreaVFX.Play(ap.vfxFile, pos, ar.timeLeft,
                        (ar.flags & Swarm::kAreaFollowPlayer) != 0, m_VFXContext);
                };

            if (ImGui::Button("最寄りの敵に詠唱##Cast at Nearest Enemy"))
            {
                Vector3 np, nv; float nd;
                if (m_Swarm->GetAimTarget(np, nv, nd)) castAt(np, false);
            }
            ImGui::SameLine();
            if (ImGui::Button("プレイヤーの位置に詠唱##Cast at Player") && hasPlayer)
                castAt(m_Registry.Get<TransformComponent>(m_Player).position, true);
        }
        else
        {
            ImGui::TextDisabled("範囲攻撃のプロファイルがまだ無い (弾エディタ F4 で作る)");
        }

        // 生成経路が通っているかの最短確認。プレイヤーの周りへ放射状に撃つ
        if (ImGui::Button("試し撃ち 100 発##Test Fire 100"))
        {
            if (m_Registry.IsValid(m_Player))
            {
                const Vector3 pp = m_Registry.Get<TransformComponent>(m_Player).position
                    + Vector3(0.0f, 1.0f, 0.0f);
                for (int i = 0; i < 100; ++i)
                {
                    const float a = DirectX::XM_2PI * (float)i / 100.0f;
                    Vector3 dir(std::cos(a), 0.0f, std::sin(a));
                    m_Swarm->SpawnProjectile(VFXId::Fireball, pp, dir * 20.0f, 10.0f, 0.25f, 3.0f);
                }
            }
        }
    }
}

void CollisionTestScene::DrawTerrainPanel()
{
    // ---------- 地形 ----------
    if (ImGui::CollapsingHeader("地形##Terrain"))
    {
        ImGui::Text("グリッド : %d x %d  (%.0fm x %.0fm)",
            m_Grid.Width(), m_Grid.Depth(),
            m_Grid.WorldWidth(), m_Grid.WorldDepth());
        TerrainSurface::Get().DrawImGui();   // 地面のテクスチャ

        auto& tc = m_TerrainConfig;
        int seed = (int)tc.seed;
        if (ImGui::InputInt("シード##Seed", &seed)) tc.seed = (uint32_t)(seed < 0 ? 0 : seed);
        ImGui::SameLine();
        if (ImGui::Button("ランダム##Random")) tc.seed = std::random_device{}() % 100000u;

        // 段々の台地。既定の地形
        ImGui::SeparatorText("段々台地 (PokeBonk 風)");
        ImGui::Checkbox("段々台地##Step Terraces", &tc.steps);
        ImGui::DragFloat("段の高さ##Step Height", &tc.stepHeight, 0.05f, 1.0f, 6.0f, "%.2f m");
        ImGui::SliderFloat("段の割合##Step Coverage", &tc.stepCoverage, 0.0f, 0.7f, "%.2f");
        ImGui::SetItemTooltip("フィールド（縁の帯を除く）のうち、1 段以上高くなる部分の割合");
        ImGui::DragFloat("段のノイズのスケール##Step Noise Scale", &tc.stepScale, 0.5f, 8.0f, 120.0f, "%.0f m");
        ImGui::Combo("段のノイズ##Step Noise", &tc.stepNoise, "グラディエント x2 (既定)\0ドメインワープ fBm\0セル (Worley)\0");
        ImGui::SliderInt("段の最大レベル##Step Max Level", &tc.stepMaxLevel, 1, 5);
        ImGui::SliderInt("段の坂の幅 (マス)##Step Ramp Width (cells)", &tc.stepRampWidth, 1, 6);
        ImGui::SliderFloat("段の坂の傾斜##Step Ramp Slope", &tc.stepRampSlopeDeg, 8.0f, 30.0f, "%.0f deg");
        ImGui::SliderInt("縁の段数##Rim Levels", &tc.stepRimLevels, 0, 4);
        ImGui::SliderInt("縁の帯 (マス / 段)##Rim Band (cells / level)", &tc.stepRimBand, 1, 6);
        ImGui::SliderInt("段の最小マス数##Step Min Cells", &tc.stepMinCells, 1, 40);
        ImGui::SliderFloat("池の割合##Pond Coverage", &tc.pondCoverage, 0.0f, 0.2f, "%.3f");
        ImGui::DragFloat("池の深さ##Pond Depth", &tc.pondDepth, 0.02f, 0.0f, 2.0f, "%.2f m");
        ImGui::DragFloat("池: 盛り上がりに置かない (m)##Pond: not on a bump (m)", &tc.pondConvexTol, 0.005f, 0.0f, 1.0f, "%.3f");
        ImGui::DragFloat("池: 6m 内の最大の高低差##Pond: max rise over 6m", &tc.pondMaxRise, 0.02f, 0.0f, 5.0f, "%.2f m");
        ImGui::DragFloat("池: くぼ地を優先する倍率##Pond: prefer hollows x", &tc.pondLowBias, 0.1f, 0.0f, 10.0f, "%.1f");
        ImGui::DragFloat("池: 1 つの池の中の最大の高低差##Pond: max spread in one pond", &tc.pondMaxSpread, 0.02f, 0.0f, 5.0f, "%.2f m");

        // 三層（山頂・平原・洞窟）。隅の組は seed で決まる
        ImGui::SeparatorText("三層 (山頂 / 平原 / 洞窟)");
        ImGui::Checkbox("三層##Layers", &tc.layers);
        ImGui::Text("山頂のマス %d   洞窟のマス %d   洞窟の深部 %s",
            (int)m_TerrainLayout.summitCells.size(), (int)m_TerrainLayout.mineCells.size(),
            m_TerrainLayout.hasMineDeep ? "あり" : "なし");
        ImGui::DragInt("山頂のサイズ##Summit Size", &tc.summitSize, 0.2f, 10, 70);
        ImGui::DragFloat("山頂の高さ##Summit Height", &tc.summitHeight, 0.1f, 2.0f, 40.0f, "%.1f m");
        ImGui::DragInt("山頂の坂の数##Summit Ramps", &tc.summitRamps, 0.1f, 0, 6);
        ImGui::DragInt("山頂の坂の幅##Summit Ramp Width", &tc.summitRampWidth, 0.1f, 1, 12);
        ImGui::DragFloatRange2("山頂の坂の傾斜##Summit Ramp Slope", &tc.summitRampSlopeMin, &tc.summitRampSlopeMax, 0.1f, 5.0f, 35.0f, "%.0f deg");
        ImGui::DragInt("洞窟のサイズ##Mine Size", &tc.mineSize, 0.2f, 10, 70);
        ImGui::DragFloat("洞窟の深さ##Mine Depth", &tc.mineDepth, 0.1f, 2.0f, 30.0f, "%.1f m");
        ImGui::DragInt("洞窟の坂の数##Mine Ramps", &tc.mineRamps, 0.1f, 0, 6);
        ImGui::DragInt("洞窟の坂の幅##Mine Ramp Width", &tc.mineRampWidth, 0.1f, 1, 8);
        ImGui::SliderFloat("洞窟の坂の傾斜##Mine Ramp Slope", &tc.mineRampSlope, 10.0f, 35.0f, "%.0f deg");
        ImGui::DragInt("洞窟の岩の数##Mine Rocks", &tc.mineRockCount, 0.5f, 0, 200);
        // 洞窟の屋根（坑を岩の塊で覆う。口は下り坂の上端）
        ImGui::Checkbox("洞窟の屋根##Mine Roof (cave)", &tc.mineRoof);
        ImGui::DragFloat("屋根の下端##Roof Bottom", &tc.roofBottom, 0.1f, 2.5f, 20.0f, "%.1f m");
        ImGui::SetItemTooltip("平原からの高さ。洞窟の天井高 = この値 + 洞窟の深さ、入口の高さ = この値");
        ImGui::DragFloat("屋根の上端##Roof Top", &tc.roofTop, 0.1f, 3.0f, 30.0f, "%.1f m");
        ImGui::DragFloat("屋根の衝突の上端##Roof Collision Top", &tc.roofCollisionTop, 0.5f, 5.0f, 100.0f, "%.0f m");
        ImGui::DragFloatRange2("屋根の岩##Roof Rocks", &tc.roofRockMin, &tc.roofRockMax, 0.1f, 0.0f, 40.0f, "%.1f m");
        ImGui::DragInt("洞窟の松明の間隔##Cave Torch Spacing", &tc.caveTorchSpacing, 0.1f, 1, 20);
        // フローフィールドの探索の打ち切り（経路長のマス数。0 = 全域）。フィールドが広いので遠くは直線追跡で構わない
        if (ImGui::DragInt("フローフィールドの範囲 (マス)##Flow Range (cells)", &m_Swarm->GetFlowField().maxRangeCells, 0.5f, 0, 300))
            m_Swarm->RequestFlowRebuild();
        ImGui::SetItemTooltip("0 = マップ全体。これより（経路の長さで）遠い敵はまっすぐ追いかける");
        // 雑魚が壁を登る：登る速さ（0 = 登らない）と、流れ場で 1m 登るのを何マス分の回り道とみなすか
        ImGui::DragFloat("雑魚の登る速さ##Mob Climb Speed", &m_Swarm->GetKindParams().climbSpeed, 0.05f, 0.0f, 10.0f, "%.2f m/s");
        if (ImGui::DragFloat("登りのコスト (マス / m)##Climb Cost (cells / m)", &m_Swarm->GetFlowField().climbCostPerMeter, 0.05f, 0.0f, 10.0f))
            m_Swarm->RequestFlowRebuild();
        if (ImGui::Checkbox("フローフィールドで登りを許可##Flow Allows Climbing", &m_Swarm->GetFlowField().allowClimb))
            m_Swarm->RequestFlowRebuild();
        ImGui::SeparatorText("平原");
        ImGui::DragInt("台地の数##Plateaus", &tc.plateauCount, 0.2f, 0, 40);
        ImGui::DragIntRange2("台地のサイズ##Plateau Size", &tc.plateauMin, &tc.plateauMax, 0.2f, 3, 20);
        ImGui::DragFloatRange2("台地の高さ##Plateau Height", &tc.heightMin, &tc.heightMax, 0.05f, 1.0f, 8.0f);
        ImGui::DragInt("台地の間隔##Plateau Gap", &tc.gap, 0.1f, 1, 10);
        ImGui::SliderFloat("2 段目の確率##2nd Tier Chance", &tc.tier2Chance, 0.0f, 1.0f);
        ImGui::DragFloatRange2("2 段目の高さ##2nd Tier Height", &tc.tier2HeightMin, &tc.tier2HeightMax, 0.05f, 1.0f, 6.0f);
        ImGui::DragInt("坂の幅##Ramp Width", &tc.rampWidth, 0.1f, 1, 5);
        ImGui::SliderFloat("坂の傾斜##Ramp Slope", &tc.rampSlopeDeg, 10.0f, 35.0f, "%.0f deg");
        ImGui::DragInt("テラスの数##Terraces", &tc.terraceCount, 0.1f, 0, 10);
        ImGui::DragFloatRange2("テラスの高さ##Terrace Height", &tc.terraceHeightMin, &tc.terraceHeightMax, 0.05f, 1.0f, 12.0f);
        ImGui::DragFloatRange2("テラスの傾斜##Terrace Slope", &tc.terraceSlopeMin, &tc.terraceSlopeMax, 0.1f, 5.0f, 35.0f, "%.0f deg");
        ImGui::DragIntRange2("テラスの上面##Terrace Top", &tc.terraceTopMin, &tc.terraceTopMax, 0.1f, 2, 16);
        ImGui::SliderFloat("テラスの 2 段目の確率##Terrace 2nd Tier", &tc.terraceTier2Chance, 0.0f, 1.0f);
        ImGui::DragFloatRange2("テラスの 2 段目の高さ##Terrace 2nd Height", &tc.terraceTier2HeightMin, &tc.terraceTier2HeightMax, 0.05f, 1.0f, 8.0f);
        ImGui::DragInt("テラスの空け幅##Terrace Clear", &tc.terraceClear, 0.1f, 1, 12);
        ImGui::DragInt("開始地点の空け幅##Spawn Clear", &tc.spawnClearRadius, 0.1f, 2, 20);
        ImGui::DragInt("木の数##Trees", &tc.treeCount, 1.0f, 0, 400);
        ImGui::DragInt("岩の数##Rocks", &tc.rockCount, 1.0f, 0, 200);
        ImGui::DragInt("茂みの数##Bushes", &tc.bushCount, 1.0f, 0, 600);
        // これより小さい木・岩は見た目だけ（格子も衝突も無し）
        ImGui::DragFloat("木が通行を塞ぐ高さ (以上)##Tree blocks if height >=", &tc.treeBlockMinHeight, 0.05f, 0.0f, 20.0f, "%.2f m");
        ImGui::DragFloat("岩が通行を塞ぐサイズ (以上)##Rock blocks if size >=", &tc.rockBlockMinSize, 0.05f, 0.0f, 10.0f, "%.2f m");
        // 縁の碗：地面そのものが縁で急な崖になる。巨石は飾り、空気壁も石の衝突も無し
        ImGui::Checkbox("縁のせり上がり (碗形の縁、Megabonk 風)##Rim Rise", &tc.rimRise);
        if (tc.rimRise)
        {
            ImGui::DragFloat("縁の幅##Rim Width", &tc.rimRiseWidth, 0.2f, 3.0f, 40.0f, "%.0f m");
            ImGui::DragFloat("縁の高さ##Rim Height", &tc.rimRiseHeight, 0.2f, 3.0f, 80.0f, "%.0f m");
            ImGui::DragFloat("縁の空け幅 (内側に置物を置かない)##Rim Clear", &tc.rimClear, 0.2f, 0.0f, 30.0f, "%.0f m");
        }
        ImGui::Checkbox("岩山 (外周の壁)##Rock Mountains (outer wall)", &tc.rockMountains);
        ImGui::DragFloat("山のスケール##Mountain Scale", &tc.mountainScale, 0.02f, 0.2f, 3.0f);
        // 巨石：数個の Rock-Set を辺に沿って引き伸ばして山に見せる。切ると「岩を 3 列に積む」
        ImGui::Checkbox("巨石の山 (少数の岩を引き伸ばす)##Boulder Mountains", &tc.boulderMountains);
        if (tc.boulderMountains)
        {
            ImGui::Checkbox("巨石: Rock-Set (PBR、写実的)##Boulders: Rock-Set", &tc.boulderRealistic);
            ImGui::DragInt("1 辺あたりの巨石の数##Boulders / Side", &tc.boulderPerSide, 0.1f, 1, 12);
            ImGui::DragFloatRange2("巨石の高さ (辺)##Boulder Height (sides)", &tc.boulderHeightMin, &tc.boulderHeightMax, 0.2f, 3.0f, 80.0f, "%.0f m");
            ImGui::DragFloatRange2("巨石の高さ (角)##Boulder Height (corners)", &tc.boulderBackHeightMin, &tc.boulderBackHeightMax, 0.2f, 3.0f, 100.0f, "%.0f m");
            ImGui::DragFloat("巨石の奥行き##Boulder Depth", &tc.boulderDepth, 0.2f, 5.0f, 80.0f, "%.0f m");
            ImGui::DragFloat("巨石の沈み込み##Boulder Sink", &tc.boulderSink, 0.01f, 0.0f, 0.6f);
            ImGui::DragFloat("巨石の中心の外側ずらし##Boulder Center Out", &tc.boulderCenterOut, 0.1f, -20.0f, 20.0f, "%.1f m");
            ImGui::SetItemTooltip("0 = 岩の中心がフィールドの縁に乗る（半分が内側）");
            // 石の凸包で当てる（外周の空気壁は石の裏の兜底へ）。切ると以前の「縁より外の見た目だけ + 縁の空気壁」
            ImGui::Checkbox("巨石の衝突 (凸包、見えない壁なし)##Boulder Collision", &tc.boulderCollide);
        }
        ImGui::Checkbox("屋根の巨石 (洞窟の丘 = 岩 3 個)##Roof Boulders", &tc.roofBoulders);
        // 一番手前の列の岩：縁から内に入る量（負 = 外）。内に入る岩だけ衝突が付く
        ImGui::DragFloatRange2("縁の岩のはみ出し##Edge Rock Intrude", &tc.edgeRockIntrudeMin, &tc.edgeRockIntrudeMax, 0.05f, -3.0f, 4.0f, "%.2f m");
        ImGui::DragFloat("縁の岩の衝突の倍率##Edge Rock Collider x", &tc.edgeRockShrink, 0.01f, 0.5f, 1.2f);
        ImGui::DragFloat("遺跡の柱のはみ出し##Ruin Column Intrude", &tc.ruinColumnIntrude, 0.01f, 0.0f, 1.0f);

        // 起伏：緩い丘 + 小さい土饅頭。台地・坂の足元は台座で均す
        ImGui::SeparatorText("起伏 (なだらかな地面)");
        ImGui::Checkbox("起伏##Relief", &tc.relief);
        ImGui::DragFloat("丘の高さ##Hill Height", &tc.hillHeight, 0.05f, 0.0f, 8.0f, "%.2f m");
        ImGui::DragFloat("丘のスケール##Hill Scale", &tc.hillScale, 0.5f, 8.0f, 200.0f, "%.0f m");
        ImGui::DragFloat("細部の高さ##Detail Height", &tc.hillDetailHeight, 0.02f, 0.0f, 3.0f, "%.2f m");
        ImGui::DragFloat("細部のスケール##Detail Scale", &tc.hillDetailScale, 0.2f, 4.0f, 60.0f, "%.0f m");
        ImGui::DragFloat("こぶの数 / 200m^2##Bumps / 200m^2", &tc.bumpCount, 1.0f, 0.0f, 400.0f, "%.0f");
        ImGui::DragFloatRange2("こぶの半径##Bump Radius", &tc.bumpRadiusMin, &tc.bumpRadiusMax, 0.05f, 0.5f, 12.0f, "%.1f m");
        ImGui::DragFloatRange2("こぶの高さ##Bump Height", &tc.bumpHeightMin, &tc.bumpHeightMax, 0.02f, 0.0f, 4.0f, "%.2f m");
        ImGui::DragFloat("こぶの最大傾斜##Bump Max Slope", &tc.bumpMaxSlope, 0.01f, 0.05f, 0.8f);
        ImGui::SetItemTooltip("こぶの高さ <= 半径 x この値（一番急な所 ~ 1.54 x 高さ / 半径）");
        ImGui::DragFloat("山頂の起伏の倍率##Summit Relief x", &tc.summitReliefMul, 0.02f, 0.0f, 2.0f);
        ImGui::SliderInt("台座の余白 (マス)##Pad Margin (cells)", &tc.padMargin, 1, 10);
        ImGui::SetItemTooltip("台地 / 坂の下で平らにした地面が、どこまでで周りの丘になじむか");
        ImGui::DragFloat("最大傾斜##Max Slope", &tc.reliefMaxSlopeDeg, 0.5f, 10.0f, 45.0f, "%.1f deg");
        ImGui::SetItemTooltip("隣り合うノード間の軸ごとの上限（斜めは最大 1.41 倍）。雑魚は 40 deg まで歩ける");
        ImGui::SliderInt("メッシュの分割数##Mesh Subdiv", &tc.reliefSubdiv, 1, 4);

        if (ImGui::Button("再生成##Regenerate"))
        {
            // seed と上の設定から作り直す（読み込んだ地図は外す）。中身は CollisionTestSceneTerrain.cpp
            m_MapFile.clear();
            MapData::PlayOverride().clear();
            RebuildTerrain();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("同じシード = 同じマップ");

        // ---- 地図のデータ（World/MapData）----
        // 今の地形（生成した物でも読んだ物でも）をそのまま保存し、読み込めば乱数なしで同じ地図になる
        ImGui::SeparatorText("マップデータ (Assets/Data/MapData/<name>.vmap)");
        ImGui::Text("現在 : %s", m_MapLoaded ? m_MapFile.c_str() : "(シードから生成)");
        ImGui::Text("箱 %zu, 凸包 %zu, 見た目 %zu, 置物 %zu, ブロック %zu",
            m_TerrainMap.boxes.size(), m_TerrainMap.hulls.size(), m_TerrainMap.visuals.size(),
            m_TerrainMap.props.size(), m_TerrainMap.blocks.size());
        ImGui::InputText("マップ名##Map Name", m_MapNameBuf, sizeof(m_MapNameBuf));
        if (ImGui::Button("マップを保存##Save Map") && m_MapNameBuf[0])
        {
            BakePlacements();   // 地図にまだ無ければ、今の箱と Boss の門の位置を入れる（F6 で動かせる）
            MapData::Save(m_MapNameBuf, m_TerrainMap);
        }
        ImGui::TextDisabled("置物 / 木箱 / ボスの門は F6 -> Battle Map で編集");
        ImGui::SameLine();
        if (ImGui::Button("マップを読み込み##Load Map") && m_MapNameBuf[0])
        {
            m_MapFile = m_MapNameBuf;
            RebuildTerrain();   // 読めなければ seed から生成する（Current の表示で分かる）
        }
        ImGui::SetItemTooltip("ステージごとのマップ: StageDef::mapFile (World/StageConfig)。起動時に VFXL_MAP=<name> で上書き");

        // 木・岩・茂み・草の描画（モデル毎の instanced + 視錐台 / 距離の間引き）
        ImGui::Separator();
        m_StaticProps.DrawImGui();
    }
}
