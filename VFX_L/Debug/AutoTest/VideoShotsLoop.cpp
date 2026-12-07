// ============================================================
// VideoShotsLoop.cpp
// TEMP-TEST: 作品紹介の動画のカット（VideoShot.h）
//   video_loop  : 遊びの流れ。倒す → 経験玉 → レベルアップの四択 → メテオを取る → 火花の出口へ置く → メテオが降る
//   video_spell : 攻撃 1 種類だけを群れへ撃つ（VFXL_SHOT_SPELL = meteor / beam / twister / icespike / poison / swordring / bats / arc）
// ============================================================
#include "Debug/AutoTest/VideoShot.h"
#include "UI/BackpackPadControl.h"
#include "UI/LevelUpUI.h"

#include <Windows.h>

namespace
{
    using Pad = BackpackPadControl;

    // ---- 遊びの流れ ----
    class VideoLoop final : public VideoShot
    {
    public:
        using VideoShot::VideoShot;
    private:
        enum class Phase { Fight, Cards, Bag, After };
        Phase m_Phase = Phase::Fight;
        float m_PhaseAt = 0.0f;
        int   m_Fired = 0;
        int   m_Spark = -1;
        int   m_TargetRow = -1, m_TargetCol = -1, m_TargetRot = 0;
        float m_NextPad = 0.0f;
        float m_DropAt = -1.0f;
        float m_NextSpawn = 0.5f;

        void Next(Phase p) { m_Phase = p; m_PhaseAt = Now(); m_Fired = 0; }

        void Setup() override
        {
            keepLevel = false;
            StopSpawning();
            ClearSpells();
            auto& bp = m_Registry.Get<BackpackComponent>(m_Player);
            m_Spark = BackpackLogic::Place(bp, ItemID::OutletSpark, 4, 0, 0);
            BackpackLogic::Place(bp, ItemID::Fireball, 1, 4, 0);
            // メテオを置く所（火花の出口）を先に調べて外す
            const int probe = PlaceAtOutlet(bp, m_Spark, ItemID::Meteor);
            if (probe >= 0)
            {
                m_TargetRow = bp.items[probe].row;
                m_TargetCol = bp.items[probe].col;
                m_TargetRot = bp.items[probe].rotation;
                BackpackLogic::Remove(bp, probe);
            }
            bp.dirty = true;
            SetCasting(true);

            auto& lv = m_Registry.Get<LevelComponent>(m_Player);
            lv.level = 6;
            lv.experience = lv.ExpToNext() * 0.82f;

            SpawnRing(PlayerPos(), 70, 7.0f, 18.0f, Swarm::kEnemyKindMob, 30.0f, 0.5f);
            recStart = 1.0f;
            recEnd = 60.0f;   // メテオが降り始めてから決める
            char line[128];
            snprintf(line, sizeof(line), "video loop target %d,%d rot %d", m_TargetRow, m_TargetCol, m_TargetRot);
            AutoTestLog(line);
        }

        void Tick(float t, float dt) override
        {
            auto& lv = m_Registry.Get<LevelComponent>(m_Player);
            const float p = t - m_PhaseAt;

            // 敵の補充と、ゆっくり歩き回る
            if (m_Phase == Phase::Fight || m_Phase == Phase::After)
            {
                const bool after = m_Phase == Phase::After;
                if (after) Move(0.0f, 0.0f);
                else Move(std::sin(t * 0.55f) * 0.45f, std::cos(t * 0.4f) * 0.35f);
                FaceNearestEnemy(dt);
                if (t >= m_NextSpawn)
                {
                    m_NextSpawn = t + (after ? 0.35f : 0.6f);
                    if (m_Swarm.GetCounters().aliveEnemies < (after ? 170u : 90u))
                        SpawnRing(PlayerPos(), after ? 24 : 14, after ? 9.0f : 13.0f, after ? 15.0f : 19.0f,
                            Swarm::kEnemyKindMob, after ? 90.0f : 30.0f, 0.5f);
                }
            }
            else Move(0.0f, 0.0f);

            switch (m_Phase)
            {
            case Phase::Fight:
                // 経験玉で上がらなければ足す
                if (!lv.IsChoosing() && t >= 5.5f) lv.experience = lv.ExpToNext() + 1.0f;
                if (lv.IsChoosing())
                {
                    lv.pendingChoices = { ItemID::Twister, ItemID::Meteor, ItemID::IceLance, ItemID::SplitRune };
                    lv.experience = 0.0f;   // 続けてもう一度上がらないように
                    AutoTestLog("video loop levelup");
                    Next(Phase::Cards);
                }
                break;

            case Phase::Cards:
            {
                auto& ui = m_GameUI.TestLevelUp();
                if (m_Fired == 3) { if (!lv.IsChoosing()) Next(Phase::Bag); break; }
                if (!m_GameUI.IsModalOpen()) { m_PhaseAt = t; break; }   // 「レベルアップ！」の案内の間は待つ
                if (m_Fired == 0 && p >= 1.1f) { ui.TestStick({ 1.0f, 0.0f }); m_Fired = 1; }
                else if (m_Fired == 1 && p >= 1.2f) { ui.TestStick({ 0.0f, 0.0f }); m_Fired = 2; }
                else if (m_Fired == 2 && p >= 2.3f)
                {
                    char line[96];
                    snprintf(line, sizeof(line), "video loop pick cursor %d", ui.GetCursor());
                    AutoTestLog(line);
                    ui.TestConfirm();
                    m_Fired = 3;
                }
                break;
            }

            case Phase::Bag:
            {
                auto& pad = m_GameUI.TestPad();
                const auto& drag = m_GameUI.GetDrag();
                if (m_Fired == 0 && p >= 0.4f) { m_GameUI.TestShow(1); m_Fired = 1; }
                else if (m_Fired == 1 && p >= 0.5f) { pad.TestPress(0, 0, 0); m_Fired = 2; }
                else if (m_Fired == 2 && p >= 1.3f) { pad.TestPress(0, 0, Pad::kY); m_Fired = 3; }   // 木箱へ
                else if (m_Fired == 3 && p >= 2.0f) { pad.TestPress(0, 0, Pad::kA); m_Fired = 4; }   // 掴む
                else if (m_Fired == 4 && p >= 2.5f) { pad.TestPress(0, 0, Pad::kY); m_Fired = 5; m_NextPad = t + 0.4f; }   // グリッドへ
                else if (m_Fired == 5 && t >= m_NextPad)
                {
                    // 1 マスずつ寄せる（回す → 縦 → 横）
                    m_NextPad = t + 0.16f;
                    if (!drag.IsActive()) { AutoTestLog("video loop lost drag"); m_Fired = 6; m_DropAt = t; }
                    else if (drag.rotation != m_TargetRot) pad.TestPress(0, 0, Pad::kRB);
                    else if (drag.dropRow != m_TargetRow) pad.TestPress(0, drag.dropRow < m_TargetRow ? 1 : -1, 0);
                    else if (drag.dropCol != m_TargetCol) pad.TestPress(drag.dropCol < m_TargetCol ? 1 : -1, 0, 0);
                    else { m_Fired = 6; m_DropAt = t + 0.35f; }
                }
                else if (m_Fired == 6 && t >= m_DropAt)
                {
                    char line[128];
                    snprintf(line, sizeof(line), "video loop drop %d,%d rot %d can %d", drag.dropRow, drag.dropCol, drag.rotation, (int)drag.canDrop);
                    AutoTestLog(line);
                    pad.TestPress(0, 0, Pad::kA);
                    m_Fired = 7;
                    m_DropAt = t;
                }
                else if (m_Fired == 7 && t >= m_DropAt + 0.6f)
                {
                    // 置けたか（火花の出口につながったか）
                    const auto& bp = m_Registry.Get<BackpackComponent>(m_Player);
                    const auto targets = BackpackLogic::GetOutletTargets(bp, m_Spark);
                    char line[96];
                    snprintf(line, sizeof(line), "video loop placed items %d outletTargets %d", (int)bp.items.size(), (int)targets.size());
                    AutoTestLog(line);
                    m_Fired = 8;
                }
                else if (m_Fired == 8 && t >= m_DropAt + 2.2f)
                {
                    m_GameUI.TestShow(0);
                    Next(Phase::After);
                    m_NextSpawn = t;
                    SpawnRing(PlayerPos(), 120, 7.0f, 15.0f, Swarm::kEnemyKindMob, 90.0f, 0.5f);
                }
                break;
            }

            case Phase::After:
                if (recEnd > 59.0f) recEnd = t + 6.0f;
                lv.experience = (std::min)(lv.experience, lv.ExpToNext() * 0.7f);   // 二度目のレベルアップは映さない
                break;
            }
        }
    };

    // ---- 攻撃 1 種類 ----
    class VideoSpell final : public VideoShot
    {
    public:
        using VideoShot::VideoShot;
    private:
        float m_NextSpawn = 1.0f;
        void Setup() override
        {
            hud = false;
            StopSpawning();
            ClearSpells();
            char name[32] = {};
            GetEnvironmentVariableA("VFXL_SHOT_SPELL", name, sizeof(name));
            const std::string s = name;
            auto& bp = m_Registry.Get<BackpackComponent>(m_Player);
            if (s == "poison") PlacePoisonSet(bp);
            else
            {
                ItemID id = ItemID::Meteor;
                if (s == "beam") id = ItemID::Beam;
                else if (s == "twister") id = ItemID::Twister;
                else if (s == "icespike") id = ItemID::IceSpike;
                else if (s == "swordring") id = ItemID::SwordRing;
                else if (s == "bats") id = ItemID::VampireBats;
                else if (s == "arc") id = ItemID::ArcBolt;
                const int i = PlaceAnywhere(id);
                PlaceRuneFor(ItemID::DoubleCastRune, i);
                PlaceRuneFor(ItemID::Magnifier, i);
            }
            bp.dirty = true;
            SetCasting(true);
            m_Registry.Get<TransformComponent>(m_Player).rotation.y = 0.0f;
            SpawnRing(PlayerPos(), 60, 5.0f, 13.0f, Swarm::kEnemyKindMob, 60.0f, 0.4f);
            recStart = 1.5f;
            recEnd = 7.5f;
            // 真上寄りから、プレイヤーを真ん中に
            camKeys = {
                { 0.0f, -12.0f, 48.0f, 9.5f, 1.0f },
                { 7.5f, 12.0f, 46.0f, 8.5f, 1.0f },
            };
            AutoTestLog(("video spell " + s).c_str());
        }
        void Tick(float t, float dt) override
        {
            FaceNearestEnemy(dt, 200.0f);
            if (t >= m_NextSpawn)
            {
                m_NextSpawn = t + 0.4f;
                if (m_Swarm.GetCounters().aliveEnemies < 70)
                    SpawnRing(PlayerPos(), 10, 10.0f, 14.0f, Swarm::kEnemyKindMob, 60.0f, 0.4f);
            }
        }
    };
}

REGISTER_BATTLE_AUTOTEST("video_loop", VideoLoop)
REGISTER_BATTLE_AUTOTEST("video_spell", VideoSpell)
