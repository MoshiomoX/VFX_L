// ============================================================
// CollisionTestScenePlayerPanels.cpp
// CollisionTestScene: ImGui panels (Wand / Player / Item Database)
// ============================================================
#include "Scene/CollisionTestScene.h"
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
#include "Player/ShieldPanel.h"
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

namespace
{
    const char* MoveDirName(MoveDirID d)
    {
        switch (d)
        {
        case MoveDirID::Forward: return "前";
        case MoveDirID::Right:   return "右";
        case MoveDirID::Back:    return "後ろ";
        case MoveDirID::Left:    return "左";
        default:                 return "-";
        }
    }
}

// ============================================================
// ImGui: 杖（集約の結果を読むだけ）
// ============================================================
void CollisionTestScene::DrawWandPanel()
{
    if (!ImGui::CollapsingHeader("杖 (集約の結果)##Wand (result of aggregation)", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (!m_Registry.IsValid(m_Player) || !m_Registry.Has<WandComponent>(m_Player))
        return;

    auto& w = m_Registry.Get<WandComponent>(m_Player);

    // マナは使い手のもの。ここでは持続判定のために regen を読むだけ
    const int lvForRegen = m_Registry.Has<LevelComponent>(m_Player) ? m_Registry.Get<LevelComponent>(m_Player).level : 1;
    const float regen = m_Registry.Has<ManaComponent>(m_Player)
        ? m_Registry.Get<ManaComponent>(m_Player).EffectiveRegen(lvForRegen) : 0.0f;

    ImGui::DragFloat("射程##Range", &w.range, 0.5f, 1.0f, 60.0f);

    // ---- 発射の仕方 ----
    int modeIdx = (int)w.castMode;
    const char* modeNames[] = { "自動", "手動", "連射 (デバッグ)" };
    if (ImGui::Combo("詠唱モード##Cast Mode", &modeIdx, modeNames, 3))
        w.castMode = (CastMode)modeIdx;
    ImGui::Checkbox("詠唱を一時停止 (デバッグ)##Casting Paused (debug)", &w.castingPaused);   // 詠唱停止（デバッグ・自動テスト専用）
    // 魔力解放（Q / パッド Y）: 3 秒消費なし、20 秒に 1 回
    if (m_Registry.Has<ManaComponent>(m_Player))
    {
        auto& mp = m_Registry.Get<ManaComponent>(m_Player);
        ImGui::Text("魔力解放 (Q): %s  残り %.1f  クールダウン %.1f",
            mp.SurgeActive() ? "オン" : "オフ", mp.surgeTime, mp.surgeCooldownLeft);
        ImGui::DragFloat("魔力解放の持続時間 (s)##Surge duration (s)", &mp.surgeDuration, 0.1f, 0.0f, 30.0f);
        ImGui::DragFloat("魔力解放のクールダウン (s)##Surge cooldown (s)", &mp.surgeCooldown, 0.5f, 0.0f, 300.0f);
        // 解放中の強化: 詠唱の計時の速さ / 持続する範囲の長さ
        ImGui::DragFloat("魔力解放中の詠唱速度の倍率##Surge cast speed x", &mp.surgeCastSpeed, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("魔力解放中の持続時間の倍率##Surge duration x", &mp.surgeDurationMul, 0.05f, 0.1f, 5.0f);
        if (ImGui::Button("魔力解放のクールダウンをリセット##Reset surge cooldown")) mp.surgeCooldownLeft = 0.0f;
    }
    // 能力アップ「魔法威力」の累積（変えたらバックパックを集約し直す）
    if (m_Registry.Has<PlayerStatsComponent>(m_Player))
    {
        auto& st = m_Registry.Get<PlayerStatsComponent>(m_Player);
        if (ImGui::DragFloat("魔法威力の倍率##Spell power x", &st.spellPower, 0.01f, 0.1f, 10.0f)
            && m_Registry.Has<BackpackComponent>(m_Player))
            m_Registry.Get<BackpackComponent>(m_Player).dirty = true;
    }

    switch (w.castMode)
    {
    case CastMode::Auto:
        ImGui::TextDisabled("ターゲットが射程内にいれば撃つ。");
        break;
    case CastMode::Manual:
        ImGui::TextDisabled("左クリック / パッド X で撃つ。照準は自動のまま。");
        ImGui::TextColored(w.castRequested ? ImVec4(1, 0.9f, 0.3f, 1) : ImVec4(0.5f, 0.5f, 0.5f, 1),
            "要求: %s", w.castRequested ? "あり" : "なし");
        break;
    case CastMode::DebugBurst:
        ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1),
            "詠唱間隔を無視する。マナの消費はそのままなので、");
        ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1),
            "実際の発射ペースはマナの回復量で決まる。");
        break;
    }

    ImGui::Text("詠唱アニメ : %.2f s", w.castAnimTimer);
    ImGui::DragFloat("アニメの長さ##Anim Duration", &w.castAnimDuration, 0.01f, 0.05f, 2.0f);

    ImGui::TextDisabled("魔法 / 範囲攻撃は読み取り専用 (バックパックから集約)");
    ImGui::Separator();

    float totalDrain = 0.0f;

    // ---- 飛行物型 ----
    for (size_t i = 0; i < w.spells.size(); ++i)
    {
        const auto& s = w.spells[i];
        const ItemCommon* c = ItemDatabase::GetCommon(s.id);
        const char* name = c ? c->name : "不明";

        ImGui::PushID((int)i);
        ImGui::Text("[%d] %s", (int)i, name);
        ImGui::Indent();
        ImGui::Text("弾数=%d  拡散=%.0f  詠唱回数=%d  遅延=%.2f",
            s.projectileCount, s.spreadAngle, s.castCount, s.castDelay);
        ImGui::Text("ダメージ=%.1f  速度=%.1f  間隔=%.2f  マナ=%.1f",
            s.damage, s.speed, s.castInterval, s.manaCost);
        ImGui::Text("待ち=%d  タイマー=%.2f", s.pendingCasts, s.castTimer);
        ImGui::Unindent();
        ImGui::PopID();

        if (s.castInterval > 0.0f)
            totalDrain += (s.manaCost * (float)s.castCount) / s.castInterval;
    }

    // ---- AOE 型（判定は GPU の Area。発動は WeaponSystem）----
    for (size_t i = 0; i < w.areas.size(); ++i)
    {
        const auto& a = w.areas[i];
        const ItemCommon* c = ItemDatabase::GetCommon(a.id);
        const char* name = c ? c->name : "不明";

        ImGui::PushID(1000 + (int)i);
        ImGui::Text("[範囲攻撃 %d] %s", (int)i, name);
        ImGui::Indent();
        ImGui::Text("半径=%.1f  持続時間=%.1f  判定間隔=%.2f  1 回のダメージ=%.1f",
            a.radius, a.duration, a.tickInterval, a.damagePerTick);
        ImGui::TextDisabled("詠唱は WeaponSystem、ダメージは GPU (プロファイル #%d)", a.profile);
        ImGui::Unindent();
        ImGui::PopID();

        if (a.castInterval > 0.0f)
            totalDrain += a.manaCost / a.castInterval;
    }

    bool sustainable = totalDrain <= regen;
    ImGui::TextColored(sustainable ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(1, 0.4f, 0.4f, 1),
        "合計消費 %.1f/s  対  回復 %.1f/s   %s",
        totalDrain, regen, sustainable ? "(撃ち続けられる)" : "(いずれ枯渇する)");
}

// ============================================================
// ImGui: プレイヤー（ステートマシン + 能力値）
// 能力値は PlayerStatsComponent を直接いじる。シーンは持たない。
// ============================================================
void CollisionTestScene::DrawPlayerPanel()
{
    if (!ImGui::CollapsingHeader("プレイヤー##Player", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (!m_Registry.IsValid(m_Player)) return;

    // ---- 位置と速度 ----
    if (m_Registry.Has<TransformComponent>(m_Player) &&
        m_Registry.Has<RigidbodyComponent>(m_Player))
    {
        auto& tf = m_Registry.Get<TransformComponent>(m_Player);
        auto& rb = m_Registry.Get<RigidbodyComponent>(m_Player);

        ImGui::Text("位置 : %.2f, %.2f, %.2f", tf.position.x, tf.position.y, tf.position.z);
        ImGui::Text("速度 : %.2f, %.2f, %.2f", rb.velocity.x, rb.velocity.y, rb.velocity.z);
        ImGui::TextColored(rb.isGrounded ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(1, 0.6f, 0.3f, 1),
            "接地 : %s", rb.isGrounded ? "はい" : "いいえ");

        ImGui::DragFloat3("開始位置##Spawn Pos", m_SpawnPos, 0.1f);
        if (ImGui::Button("開始位置に戻す##Reset to Spawn"))
        {
            tf.position = { m_SpawnPos[0], m_SpawnPos[1], m_SpawnPos[2] };
            rb.velocity = { 0, 0, 0 };
        }
    }

    // ---- 体力 ----
    if (m_Registry.Has<HealthComponent>(m_Player))
    {
        auto& hp = m_Registry.Get<HealthComponent>(m_Player);
        char buf[64];
        sprintf_s(buf, "%.0f / %.0f", hp.current, hp.max);
        ImGui::ProgressBar(hp.current / hp.max, ImVec2(-1, 0), buf);
    }
    ShieldPanel::Draw(m_Registry, m_Player);   // シールド（HP の次に受ける順）
    m_Lifesteal.DrawImGui();   // 吸血

    // ---- 魔力 ----
    // 実行時に書くのは ManaSystem だけ。
    // ここで max / regen を触るのはデバッグ調整の例外（hp や stats と同じ扱い）。
    if (m_Registry.Has<ManaComponent>(m_Player))
    {
        auto& mana = m_Registry.Get<ManaComponent>(m_Player);
        char mbuf[64];
        sprintf_s(mbuf, "%.0f / %.0f", mana.current, mana.max);
        ImGui::ProgressBar((mana.max > 0.0f) ? mana.current / mana.max : 0.0f,
            ImVec2(-1, 0), mbuf);
        ImGui::DragFloat("最大マナ##Mana Max", &mana.max, 1.0f, 10.0f, 1000.0f);
        ImGui::DragFloat("マナ回復##Mana Regen", &mana.regen, 0.5f, 0.0f, 300.0f);
        // 回復はレベルで伸びる。実際の回復 = Mana Regen × (1 + 下の値 × (Lv - 1))
        ImGui::DragFloat("レベルごとのマナ回復の伸び##Mana Regen / Level", &mana.regenPerLevel, 0.005f, 0.0f, 2.0f, "%.3f");
        const int lv = m_Registry.Has<LevelComponent>(m_Player) ? m_Registry.Get<LevelComponent>(m_Player).level : 1;
        ImGui::Text("実際の回復 %.1f / s (Lv %d)", mana.EffectiveRegen(lv), lv);
    }
    // ---- 経験値とレベル ----
    if (m_Registry.Has<LevelComponent>(m_Player))
    {
        auto& lv = m_Registry.Get<LevelComponent>(m_Player);

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 1, 1), "レベル %d", lv.level);

        char ebuf[64];
        sprintf_s(ebuf, "%.0f / %.0f", lv.experience, lv.ExpToNext());
        ImGui::ProgressBar(lv.Progress(), ImVec2(-1, 0), ebuf);

        if (lv.IsChoosing())
            ImGui::TextColored(ImVec4(1, 0.9f, 0.3f, 1),
                "報酬を選択中 (選択肢 %zu 個)", lv.pendingChoices.size());

        ImGui::Text("レベルアップ回数 : %d", m_LevelUpSystem.GetTotalLevelUps());
        ImGui::DragInt("選択肢の数##Choice Count", &m_LevelUpSystem.choiceCount, 1, 1, 5);
        ImGui::DragFloat("能力カードの重み##Stat Card Weight", &m_LevelUpSystem.statWeight, 0.01f, 0.0f, 2.0f);
        // 稀有度：1 枚がレア / レジェンドになる率を経過時間の点で決め、間は直線。金色の箱は + Premium Minutes
        if (ImGui::TreeNode("レアリティ (カード)##Rarity (cards)"))
        {
            auto& o = m_LevelUpSystem.rarityOdds;
            float now[Rarity::kCount], premium[Rarity::kCount];
            Rarity::Chances(m_LevelUpSystem.runMinutes, o, now);
            Rarity::Chances(m_LevelUpSystem.runMinutes + m_LevelUpSystem.premiumMinutes, o, premium);
            ImGui::Text("%.1f 分: カード 1 枚あたり N %.1f%% / R %.1f%% / L %.1f%%   (金の宝箱: R %.1f%% / L %.1f%%)", m_LevelUpSystem.runMinutes,
                now[0] * 100.0f, now[1] * 100.0f, now[2] * 100.0f, premium[1] * 100.0f, premium[2] * 100.0f);
            ImGui::DragFloat4("経過時間 (分、各点)##Minutes (points)", o.minute, 0.5f, 0.0f, 100.0f);
            ImGui::DragFloat4("レアの確率##Rare chance", o.rare, 0.005f, 0.0f, 1.0f);
            ImGui::DragFloat4("レジェンドの確率##Legendary chance", o.legend, 0.002f, 0.0f, 1.0f);
            ImGui::DragFloat("金の宝箱の加算時間 (分)##Premium Minutes +", &m_LevelUpSystem.premiumMinutes, 0.5f, 0.0f, 30.0f);
            ImGui::DragFloat("設置枠カードの重み##Frame Weight", &m_LevelUpSystem.frameWeight, 0.01f, 0.0f, 2.0f);
            ImGui::DragInt("設置枠の天井 (提示回数、0 = オフ)##Frame Pity", &m_LevelUpSystem.framePity, 1, 0, 10);
            ImGui::Text("設置枠が出ていない提示回数: %d", lv.framesMissed);
            ImGui::Checkbox("シールドのカード (能力カードがオフでも出す)##Shield card", &m_LevelUpSystem.shieldCard);
            ImGui::TreePop();
        }
        // 金貨：経験値 × goldPerExp で増える。引き直しの値段 = base + step × 回数
        if (m_Registry.Has<WalletComponent>(m_Player))
        {
            auto& wallet = m_Registry.Get<WalletComponent>(m_Player);
            ImGui::Text("ゴールド %d   (獲得 %.0f, 使用 %.0f)   次の引き直し %d", wallet.Coins(), wallet.earned, wallet.spent,
                m_LevelUpSystem.RerollCost(lv));
            ImGui::DragFloat("経験値あたりのゴールド##Gold / Exp", &wallet.goldPerExp, 0.005f, 0.0f, 2.0f, "%.3f");
            ImGui::DragInt("引き直しの基本価格##Reroll Base Cost", &m_LevelUpSystem.rerollBaseCost, 1, 0, 1000);
            ImGui::DragInt("引き直しの値上がり幅##Reroll Step Cost", &m_LevelUpSystem.rerollStepCost, 1, 0, 1000);
            if (ImGui::Button("ゴールド +100##+100 Gold")) wallet.Earn(100.0f);
        }
        ImGui::DragFloat("必要経験値の基本値##Exp Base", &lv.expBase, 5.0f, 10.0f, 1000.0f);
        ImGui::DragFloat("必要経験値 / レベル##Exp / Level", &lv.expPerLevel, 1.0f, 0.0f, 500.0f);
        ImGui::DragFloat("必要経験値 / レベル^2##Exp / Level^2", &lv.expPerLevelSq, 0.1f, 0.0f, 50.0f);

        if (ImGui::Button("経験値 +50##+50 Exp")) lv.experience += 50.0f;
        ImGui::SameLine();
        if (ImGui::Button("レベルをリセット##Reset Level"))
        {
            lv.level = 1;
            lv.experience = 0.0f;
            lv.ClearChoices();
        }
    }

    // ---- ステートマシン（3層）----
    if (m_Registry.Has<PlayerStateComponent>(m_Player))
    {
        auto& state = m_Registry.Get<PlayerStateComponent>(m_Player);

        const char* moveNames[] = { "待機", "走り", "ジャンプ", "落下", "スライディング" };   // MoveStateID と同じ並び
        const char* actionNames[] = { "なし", "詠唱中" };
        const char* dmgNames[] = { "通常", "被弾", "死亡" };

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 1, 1), "ステートマシン (3 層)");
        ImGui::Text("移動     : %-6s  %.2fs", moveNames[(int)state.move], state.moveTime);
        ImGui::Text("行動     : %-8s  %.2fs", actionNames[(int)state.action], state.actionTime);

        ImVec4 dcol = state.IsDead() ? ImVec4(1, 0.3f, 0.3f, 1)
            : (state.damage == DamageStateID::Hurt) ? ImVec4(1, 0.8f, 0.3f, 1)
            : ImVec4(0.4f, 1, 0.4f, 1);
        ImGui::TextColored(dcol, "ダメージ : %-7s  %.2fs",
            dmgNames[(int)state.damage], state.damageTime);

        if (state.IsInvincible())
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 1, 1),
                "  無敵 %.2fs", state.invincibleTimer);

        const uint32_t mask = state.SuppressMask();
        if (mask != Mask_None)
            ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "  抑止中: %s%s",
                (mask & Mask_Move) ? "移動 " : "", (mask & Mask_Action) ? "行動" : "");

        ImGui::DragFloat("被弾硬直の時間##Hurt Duration", &state.hurtDuration, 0.01f, 0.0f, 2.0f);
        ImGui::DragFloat("被弾後の無敵時間##Invincible Time", &state.invincibleAfterHit, 0.05f, 0.0f, 5.0f);

        if (ImGui::Button("10 ダメージを受ける##Take 10 Damage"))
            PlayerStateSystem::TryApplyHit(m_Registry, m_Player, 10.0f);
        ImGui::SameLine();
        if (ImGui::Button("復活##Revive"))
        {
            auto& hp = m_Registry.Get<HealthComponent>(m_Player);
            hp.current = hp.max;
            state.damage = DamageStateID::Normal;
            state.damageTime = 0.0f;
            state.invincibleTimer = 0.0f;
        }
    }

    // ---- アニメ（ステートマシン → クリップの写像の確認用）----
    if (m_Registry.Has<SkinnedAnimComponent>(m_Player))
    {
        auto& anim = m_Registry.Get<SkinnedAnimComponent>(m_Player);
        auto clipName = [&](const SkinnedAnimLayer& L) -> const char*
            {
                return (anim.model && L.clip >= 0) ? anim.model->GetClipName(L.clip).c_str() : "-";
            };

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 1, 1), "アニメーション (3 層)");
        ImGui::Text("基本 : %-18s %.2fs", clipName(anim.base), anim.base.time);
        ImGui::Text("上半身 : %-18s %.2fs  w=%.2f%s", clipName(anim.upper), anim.upper.time,
            anim.upper.weight, anim.upper.finished ? " (終了)" : "");
        ImGui::Text("上書き : %-18s %.2fs  w=%.2f%s", clipName(anim.over), anim.over.time,
            anim.over.weight, anim.over.finished ? " (終了)" : "");
        ImGui::Checkbox("スキニングモデルを表示##Show Skinned", &anim.visible);
        ImGui::SameLine();
        ImGui::DragFloat("ヨーのオフセット##Yaw Offset", &anim.yawOffsetDeg, 1.0f, -180.0f, 180.0f);
        ImGui::DragFloat3("モデルのオフセット##Model Offset", &anim.offset.x, 0.01f);
    }

    // ---- 能力値 ----
    if (m_Registry.Has<PlayerStatsComponent>(m_Player))
    {
        auto& stats = m_Registry.Get<PlayerStatsComponent>(m_Player);

        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 1, 1), "能力値 (PlayerStatsComponent)");

        bool dirty = false;
        dirty |= ImGui::DragFloat("半径##Radius", &stats.radius, 0.01f, 0.05f, 3.0f);
        dirty |= ImGui::DragFloat("高さ##Height", &stats.height, 0.01f, 0.05f, 5.0f);
        dirty |= ImGui::ColorEdit3("色##Color", m_PlayerColor);
        if (dirty) RebuildPlayerMesh();

        // 無敵（手で遊んで確かめる時用。HP 0 でも死なない）
        if (m_Registry.Has<HealthComponent>(m_Player))
        {
            auto& hp = m_Registry.Get<HealthComponent>(m_Player);
            ImGui::Checkbox("無敵モード##God mode", &hp.invincible);
            ImGui::SameLine();
            ImGui::Text("HP %.0f / %.0f", hp.current, hp.max);
        }
        ImGui::DragFloat("HP 回復 (/s)##HP Regen (/s)", &stats.healthRegen, 0.01f, 0.0f, 50.0f);
        ImGui::DragFloat("移動速度##Move Speed", &stats.moveSpeed, 0.1f, 0.0f, 30.0f);
        ImGui::DragFloat("ジャンプ力##Jump Power", &stats.jumpPower, 0.1f, 0.0f, 30.0f);
        ImGui::DragInt("追加ジャンプ回数##Extra Jumps", &stats.extraJumps, 0.1f, 0, 10);
        ImGui::DragFloat("空中ジャンプの減衰##Air Jump Falloff", &stats.airJumpFalloff, 0.01f, 0.0f, 1.0f);

        // ---- 滑り（左 Ctrl / パッド X）----
        if (ImGui::TreeNode("スライディング##Slide"))
        {
            if (m_Registry.Has<RigidbodyComponent>(m_Player))
            {
                const auto& rb = m_Registry.Get<RigidbodyComponent>(m_Player);
                const float hs = std::sqrt(rb.velocity.x * rb.velocity.x + rb.velocity.z * rb.velocity.z);
                const float slopeDeg = DirectX::XMConvertToDegrees(std::acos((std::min)(1.0f, rb.groundNormal.y)));
                const bool sliding = m_Registry.Has<PlayerStateComponent>(m_Player)
                    && m_Registry.Get<PlayerStateComponent>(m_Player).slideActive;
                ImGui::Text("速度 %.1f m/s  地面の傾斜 %.0f deg  %s", hs, slopeDeg, sliding ? "スライディング中" : "");
            }
            ImGui::DragFloat("初速の倍率 (x 移動速度)##Boost (x moveSpeed)", &stats.slideBoost, 0.02f, 1.0f, 4.0f);
            ImGui::DragFloat("加速のクールダウン (s)##Boost Cooldown (s)", &stats.slideBoostCooldown, 0.05f, 0.0f, 5.0f);
            ImGui::DragFloat("摩擦 (m/s2)##Friction (m/s2)", &stats.slideFriction, 0.1f, 0.0f, 40.0f);
            ImGui::DragFloat("坂での重力 (m/s2)##Slope Gravity (m/s2)", &stats.slideGravity, 0.5f, 0.0f, 100.0f);
            ImGui::DragFloat("最高速度 (m/s)##Max Speed (m/s)", &stats.slideMaxSpeed, 0.5f, 1.0f, 60.0f);
            ImGui::DragFloat("最低速度 (m/s)##Min Speed (m/s)", &stats.slideMinSpeed, 0.1f, 0.0f, 20.0f);
            ImGui::DragFloat("旋回速度 (deg/s)##Turn Rate (deg/s)", &stats.slideTurnRate, 1.0f, 0.0f, 720.0f);
            ImGui::DragFloat("勢いの減衰 (m/s2)##Momentum Decay (m/s2)", &stats.momentumDecay, 0.1f, 0.0f, 40.0f);
            ImGui::DragFloat("空中での勢いの減衰##Momentum Decay Air", &stats.momentumDecayAir, 0.1f, 0.0f, 40.0f);
            ImGui::DragFloat("勢いの旋回速度 (deg/s)##Momentum Turn (deg/s)", &stats.momentumTurnRate, 1.0f, 0.0f, 1080.0f);
            ImGui::DragFloat("体の傾き (deg)##Lean (deg)", &m_PlayerAnimSystem.slideLeanDeg, 0.5f, -45.0f, 60.0f);
            ImGui::TreePop();
        }

        // ---- 歩様（Walk / Jog / Sprint と再生速度）----
        if (ImGui::TreeNode("移動アニメ##Locomotion"))
        {
            auto& pa = m_PlayerAnimSystem;
            static const char* kGaitNames[] = { "歩き", "小走り", "全力疾走" };
            ImGui::Text("歩様 %s  再生速度 %.2f", kGaitNames[std::clamp(pa.CurrentGait(), 0, 2)], pa.CurrentPlayRate());
            ImGui::DragFloat("歩きの基準速度##Walk ref speed", &pa.walkRefSpeed, 0.01f, 0.1f, 10.0f);
            ImGui::DragFloat("小走りの基準速度##Jog ref speed", &pa.jogRefSpeed, 0.01f, 0.1f, 15.0f);
            ImGui::DragFloat("全力疾走の基準速度##Sprint ref speed", &pa.sprintRefSpeed, 0.01f, 0.1f, 20.0f);
            ImGui::DragFloat("歩き -> 小走り (m/s)##Walk -> Jog (m/s)", &pa.walkToJog, 0.05f, 0.0f, 10.0f);
            ImGui::DragFloat("小走り -> 全力疾走 (m/s)##Jog -> Sprint (m/s)", &pa.jogToSprint, 0.05f, 0.0f, 20.0f);
            ImGui::DragFloat("ヒステリシス (m/s)##Hysteresis (m/s)", &pa.gaitHysteresis, 0.01f, 0.0f, 3.0f);
            ImGui::DragFloat("最低再生速度##Min play rate", &pa.minPlayRate, 0.01f, 0.1f, 1.0f);
            ImGui::DragFloat("最高再生速度##Max play rate", &pa.maxPlayRate, 0.01f, 1.0f, 4.0f);

            // 向き（カメラの前から見た進む方向 → 体をそちらへ振り向かせる）
            ImGui::SeparatorText("向き");
            if (m_Registry.Has<PlayerStateComponent>(m_Player))
            {
                const auto& st = m_Registry.Get<PlayerStateComponent>(m_Player);
                ImGui::Text("移動方向 %s (カメラから %.0f deg)", MoveDirName(st.moveDir), st.moveAngleCam);
            }
            ImGui::DragFloat("振り向きの速さ (deg/s)##Face turn rate (deg/s)", &stats.faceTurnRate, 5.0f, 30.0f, 3000.0f);
            ImGui::TreePop();
        }

        // ---- マントの揺れ（ClothChainSystem）----
        if (m_Registry.Has<ClothChainComponent>(m_Player) && ImGui::TreeNode("マント (布のチェーン)##Cape (cloth chain)"))
        {
            ClothChainSystem::DrawImGui(m_Registry.Get<ClothChainComponent>(m_Player));
            ImGui::TreePop();
        }

        // ---- 被弾のノックバック（距離は体分 = 体の幅単位）----
        if (ImGui::TreeNode("ノックバック##Knockback"))
        {
            const float body = stats.radius * 2.0f;
            ImGui::Text("体の幅 %.2f m", body);
            ImGui::DragFloat("近接 (体の幅)##Melee (bodies)", &stats.knockMeleeBodies, 0.01f, 0.0f, 3.0f);
            ImGui::SameLine(); ImGui::TextDisabled("= %.2f m", stats.knockMeleeBodies * body);
            ImGui::DragFloat("近接の時間 (s)##Melee time (s)", &stats.knockMeleeTime, 0.005f, 0.02f, 1.0f);
            ImGui::DragFloat("爆風 (体の幅)##Blast (bodies)", &stats.knockBlastBodies, 0.01f, 0.0f, 5.0f);
            ImGui::SameLine(); ImGui::TextDisabled("= %.2f m", stats.knockBlastBodies * body);
            ImGui::DragFloat("爆風の時間 (s)##Blast time (s)", &stats.knockBlastTime, 0.005f, 0.02f, 1.0f);
            ImGui::DragFloat("爆風の浮き上がり (m/s)##Blast lift (m/s)", &stats.knockBlastLift, 0.1f, 0.0f, 15.0f);
            // 体の前から打たれた事にして後ろへ下げる（被弾はしない）
            const float yaw = DirectX::XMConvertToRadians(m_Registry.Get<TransformComponent>(m_Player).rotation.y);
            const Vector2 back(-std::sin(yaw), -std::cos(yaw));
            if (ImGui::Button("近接を試す##Test melee")) PlayerControlSystem::ApplyKnockback(m_Registry, m_Player, back, false);
            ImGui::SameLine();
            if (ImGui::Button("爆風を試す##Test blast")) PlayerControlSystem::ApplyKnockback(m_Registry, m_Player, back, true);
            ImGui::TreePop();
        }
    }

    // 重力はプレイヤーの能力ではなく環境の値なのでシーンが持つ
    ImGui::Separator();
    ImGui::DragFloat("重力 (シーン)##Gravity (scene)", &m_Gravity, 0.5f, -100.0f, 0.0f);
}

void CollisionTestScene::DrawItemDatabasePanel()
{
    // ---------- Item Database ----------
    if (ImGui::CollapsingHeader("アイテムデータベース##Item Database"))
    {
        for (ItemID id : ItemDatabase::GetAllIDs())
        {
            const ItemCommon* c = ItemDatabase::GetCommon(id);
            if (!c) continue;

            const char* cat = "?";
            switch (c->category)
            {
            case ItemCategory::Projectile: cat = "弾"; break;
            case ItemCategory::Function:   cat = "機能";   break;
            case ItemCategory::Area:       cat = "範囲攻撃";       break;
            case ItemCategory::Frame:      cat = "設置枠";      break;
            case ItemCategory::Summon:     cat = "召喚";     break;
            case ItemCategory::Unknown:    cat = "不明";    break;
            }

            ImGui::TextColored(ImVec4(c->color.x, c->color.y, c->color.z, 1.0f),
                "%-14s [%s]  占有マス=%zu  影響マス=%zu  アイコン=%s",
                c->name, cat, c->occupyCells.size(), c->influenceCells.size(),
                c->iconPath ? "あり" : "なし");
        }
    }
}
