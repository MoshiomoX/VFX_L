// ============================================================
// BossAttacksPanel.cpp
// BossAttacks の調整パネル（Enemies パネルの「Boss Attacks」）
// ============================================================
#include "Enemy/Boss/BossAttacks.h"
#include "Swarm/SwarmTypes.h"
#include "imgui.h"

void BossAttacks::DrawImGui()
{
    ImGui::TextColored(ImVec4(0.85f, 0.4f, 1.0f, 1), "ボスの技");
    ImGui::Text("技 %s (%.1f s)  次の技まで %.1f s  輪 %d  衝撃波 %s  | 斉射 %u 爆発 %u",
        BossMoveName(m_Move), m_MoveTime, m_Gap, (int)m_Rings.size(), m_WaveOn ? "オン" : "オフ", volleys, blasts);
    ImGui::Checkbox("有効##boss", &enabled);
    ImGui::DragFloat("体のスケール##boss", &bodyScale, 0.05f, 1.0f, 8.0f);   // Boss 毎（Configure が入れる。狼人 3.8）
    ImGui::DragFloat("最初の技までの遅延 (s)##boss", &firstDelay, 0.1f, 0.0f, 60.0f);
    ImGui::DragFloat("技の間隔 (s)##boss", &gap, 0.1f, 0.0f, 60.0f);
    ImGui::DragFloat("狂暴化時の技の間隔 (s)##boss", &gapEnraged, 0.1f, 0.0f, 60.0f);
    ImGui::SliderFloat("狂暴化する HP 割合##boss", &enrageHpRatio, 0.0f, 1.0f);
    ImGui::SliderFloat("連続技の確率 (狂暴化時)##boss", &comboChance, 0.0f, 1.0f);
    ImGui::DragFloat("範囲 (m)##boss", &range, 0.5f, 1.0f, 200.0f);
    ImGui::Checkbox("狂暴化の咆哮##boss", &enrageRoar);   // 狂暴の咆哮
    ImGui::SameLine();
    ImGui::Text("%s", m_EnrageRoarDone ? "(この戦闘では済み)" : "");
    ImGui::DragFloat("咆哮の時間 (s)##boss", &enrageRoarTime, 0.05f, 0.05f, 5.0f);
    ImGui::DragFloat("咆哮の輪 (m)##boss", &enrageRingMax, 0.5f, 1.0f, 40.0f);
    if (ImGui::Button("重撃を出す")) QueueMove(BossMove::Slam);
    ImGui::SameLine();
    if (ImGui::Button("投石雨を出す")) QueueMove(BossMove::RockRain);
    ImGui::SameLine();
    if (ImGui::Button("衝撃波を出す")) QueueMove(BossMove::Shockwave);
    ImGui::SameLine();
    if (ImGui::Button("突進を出す")) QueueMove(BossMove::Charge);
    ImGui::SameLine();
    if (ImGui::Button("召喚を出す")) QueueMove(BossMove::Summon);
    if (ImGui::Button("砂の槍を出す")) QueueMove(BossMove::SandSpear);
    ImGui::SameLine();
    if (ImGui::Button("砂潜り奇襲を出す")) QueueMove(BossMove::Burrow);
    ImGui::SameLine();
    if (ImGui::Button("流砂を出す")) QueueMove(BossMove::Quicksand);
    ImGui::SameLine();
    if (ImGui::Button("毒針を出す")) QueueMove(BossMove::Sting);
    ImGui::SameLine();
    if (ImGui::Button("鋏の薙ぎ払いを出す")) QueueMove(BossMove::ClawSweep);
    ImGui::SameLine();
    if (ImGui::Button("鎖の引き寄せを出す")) QueueMove(BossMove::ChainPull);
    if (ImGui::Button("飛びかかりを出す")) QueueMove(BossMove::Pounce);
    ImGui::SameLine();
    if (ImGui::Button("爪の三連を出す")) QueueMove(BossMove::ClawCombo);
    ImGui::SameLine();
    if (ImGui::Button("遠吠えを出す")) QueueMove(BossMove::Howl);
    ImGui::SameLine();
    if (ImGui::Button("角の振り上げを出す")) QueueMove(BossMove::AntlerToss);
    ImGui::SameLine();
    if (ImGui::Button("角の雷撃を出す")) QueueMove(BossMove::AntlerBolt);
    if (ImGui::Button("砂嵐召喚を出す")) QueueMove(BossMove::DustDevils);
    ImGui::SameLine();
    if (ImGui::Button("炎の息を出す")) QueueMove(BossMove::DjinnBreath);
    ImGui::SameLine();
    if (ImGui::Button("砂渡りを出す")) QueueMove(BossMove::DjinnShift);
    ImGui::SameLine();
    if (ImGui::Button("砂の拳を出す")) QueueMove(BossMove::SandFist);
    ImGui::SameLine();
    if (ImGui::Button("魔神を二段目へ")) ForceDjinnPhase2();
    if (ImGui::Button("呪いの玉を出す")) QueueMove(BossMove::CurseOrbs);
    ImGui::SameLine();
    if (ImGui::Button("死者の目覚めを出す")) QueueMove(BossMove::RaiseDead);
    ImGui::SameLine();
    if (ImGui::Button("影へ消えさせる")) QueueMove(BossMove::ShadowStep);
    ImGui::SameLine();
    if (ImGui::Button("呪いの床を出す")) QueueMove(BossMove::CurseFloor);
    if (ImGui::Button("急降下を出す")) QueueMove(BossMove::BeastDive);
    ImGui::SameLine();
    if (ImGui::Button("石化の息を出す")) QueueMove(BossMove::PetrifyBreath);
    ImGui::SameLine();
    if (ImGui::Button("翼の突風を出す")) QueueMove(BossMove::WingGust);
    ImGui::SameLine();
    if (ImGui::Button("尾の薙ぎ払いを出す")) QueueMove(BossMove::TailSweep);
    ImGui::SameLine();
    if (ImGui::Button("守護獣を二段目へ")) ForceDjinnPhase2();
    if (ImGui::Button("天からの圧殺を出す")) QueueMove(BossMove::SkyCrush);
    ImGui::SameLine();
    if (ImGui::Button("石羽の散弾を出す")) QueueMove(BossMove::FeatherShards);

    // 面毎の Boss（StageDef::boss）。ここで替えると技の有り / 無し・召喚の種類・体の色が入れ替わる
    int type = (int)m_Type;
    const char* types[] = { "岩の巨人 (草原)", "砂の守護者 (砂漠)", "大サソリ (砂漠 2)", "雷鳴の雄鹿 (草原 3)", "墓守の騎士 (遺跡 1)", "月下の狼人 (草原 2)", "砂嵐の魔神 (砂漠 3)", "骸の王 (遺跡 3)", "石の守護獣 (遺跡 2)" };
    if (ImGui::Combo("ボスの種類##boss", &type, types, (int)BossType::Count))
        Configure((BossType)type);
    ImGui::ColorEdit3("体の色味##boss", &bodyTint.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    ImGui::Text("流砂 %s  半径 %.1f  強さ %.2f  潜り %.2f",
        m_SandField.active ? "オン" : "オフ", m_SandField.radius, m_SandField.strength, m_BurrowSink);

    if (ImGui::TreeNode("技の選び方 (BossBrain)"))
    {
        brain.DrawImGui();
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("重撃"))
    {
        ImGui::DragInt("輪の数", &count, 1, 1, 12);
        ImGui::DragFloat("間隔 (s)", &spacing, 0.01f, 0.0f, 3.0f);
        ImGui::DragFloat("予兆の時間 (s)", &warnTime, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("半径 (m)", &radius, 0.05f, 0.5f, 10.0f);
        ImGui::DragFloat("ダメージ (基礎)", &damage, 0.5f, 0.0f, 500.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("投石雨"))
    {
        ImGui::DragInt("岩の数", &rockCount, 1, 1, 40);
        ImGui::DragFloat("間隔 (s)", &rockSpacing, 0.01f, 0.0f, 2.0f);
        ImGui::DragFloat("予兆の時間 (s)", &rockWarn, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("半径 (m)", &rockRadius, 0.05f, 0.3f, 10.0f);
        ImGui::DragFloat("散らばり (m)", &rockSpread, 0.1f, 0.0f, 40.0f);
        ImGui::DragFloat("ダメージ (基礎)", &rockDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("落下時間 (s)", &rockFallTime, 0.01f, 0.0f, 2.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("衝撃波"))
    {
        ImGui::DragFloat("予備動作 (s)", &waveWindup, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("予備動作の輪 (m)", &waveWindupRadius, 0.1f, 0.5f, 20.0f);
        ImGui::DragFloat("速度 (m/s)", &waveSpeed, 0.1f, 1.0f, 60.0f);
        ImGui::DragFloat("最大半径 (m)", &waveMaxRadius, 0.5f, 2.0f, 100.0f);
        ImGui::DragFloat("帯の幅 (m)", &waveBand, 0.05f, 0.1f, 10.0f);
        ImGui::DragFloat("跳んで避けられる高さ (m)", &waveDodgeHeight, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("ダメージ (基礎)", &waveDamage, 0.5f, 0.0f, 500.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("突進"))
    {
        ImGui::DragFloat("予備動作 (s)", &chargeWindup, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("速度 (m/s)", &chargeSpeed, 0.5f, 1.0f, 80.0f);
        ImGui::DragFloat("長さ (m)", &chargeLength, 0.5f, 1.0f, 100.0f);
        ImGui::DragFloat("道筋の輪 (m)", &chargeLaneRadius, 0.05f, 0.2f, 10.0f);
        ImGui::DragFloat("道筋の輪の間隔 (m)", &chargeLaneSpacing, 0.05f, 0.5f, 10.0f);
        ImGui::DragFloat("当たり半径 (m)", &chargeHitRadius, 0.05f, 0.5f, 10.0f);
        ImGui::DragFloat("ダメージ (基礎)", &chargeDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("雷鳴の雄鹿 (道筋に沿って雷)");
        ImGui::Checkbox("雄鹿の雷", &stagThunder);
        ImGui::DragFloat("雷の予兆 (s)", &stagThunderWarn, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("雷のダメージ (基礎)", &stagThunderDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("雷の半径 (m)", &stagThunderRadius, 0.05f, 0.3f, 6.0f);
        ImGui::DragFloat("頭の振り上げ (s)", &stagTossTime, 0.01f, 0.02f, 1.0f);
        ImGui::DragFloat("頭の戻り (s)", &stagRecoverTime, 0.01f, 0.02f, 2.0f);
        ImGui::DragInt("狂暴化時の突進回数", &chargeCountEnraged, 0.1f, 1, 8);
        ImGui::DragFloat("連続突進の予備動作 (s)", &chargeRewindup, 0.05f, 0.05f, 3.0f);
        ImGui::TreePop();
    }
    // 雷鳴の雄鹿の専用の技
    if (ImGui::TreeNode("雷鳴の雄鹿: 角の振り上げ / 角の雷撃"))
    {
        ImGui::SeparatorText("角の振り上げ (正面の扇、高く打ち上げる)");
        ImGui::DragFloat("振り上げの予備動作 (s)", &tossWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("振り上げの半径 (m)", &tossRadius, 0.1f, 0.5f, 15.0f);
        ImGui::DragFloat("振り上げの半角 (deg)", &tossHalfDeg, 1.0f, 5.0f, 90.0f);
        ImGui::DragFloat("振り上げを跳んで避けられる高さ (m)", &tossDodgeHeight, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("振り上げのダメージ (基礎)", &tossDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("振り上げ後の硬直 (s)", &tossRest, 0.05f, 0.05f, 3.0f);
        ImGui::Checkbox("振り上げの予兆の扇", &tossWarn);
        ImGui::SeparatorText("角の雷撃 (扇状に並んだ帯に沿って雷)");
        ImGui::DragFloat("雷撃の予備動作 (s)", &boltWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragInt("雷撃の本数", &boltCount, 0.1f, 1, 9);
        ImGui::DragInt("狂暴化時の雷撃の本数", &boltCountEnraged, 0.1f, 1, 9);
        ImGui::DragFloat("雷撃の帯の角度間隔 (deg)", &boltFanDeg, 0.5f, 1.0f, 60.0f);
        ImGui::DragFloat("雷撃の長さ (m)", &boltLength, 0.5f, 2.0f, 40.0f);
        ImGui::DragFloat("雷撃の幅 (m)", &boltWidth, 0.05f, 0.2f, 5.0f);
        ImGui::DragFloat("雷撃のダメージ (基礎)", &boltDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("雷撃後の硬直 (s)", &boltRest, 0.05f, 0.05f, 3.0f);
        ImGui::Checkbox("テスト: 狂暴化扱いにする", &testEnraged);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("召喚"))
    {
        ImGui::DragFloat("予備動作 (s)", &summonWindup, 0.05f, 0.0f, 5.0f);
        ImGui::DragInt("数", &summonCount, 1, 1, 30);
        ImGui::DragInt("狂暴化時の数", &summonCountEnraged, 1, 1, 30);
        for (int k = 0; k < kSummonPicks; ++k)
        {
            ImGui::PushID(k);
            int kind = (int)summonPicks[k].kind;
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::InputInt("##kind", &kind)) summonPicks[k].kind = (uint32_t)std::clamp(kind, 0, (int)Swarm::kEnemyKindDashBomber);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat("種類 / 重み", &summonPicks[k].weight, 0.01f, 0.0f, 10.0f);
            ImGui::PopID();
        }
        ImGui::TextDisabled("種類: 0 雑魚 1 自爆兵 10 トゲ玉 11 砂潜り 12 砂嵐の術師");
        ImGui::DragFloat2("出現距離 最小 / 最大 (m)", &summonRingMin, 0.1f, 0.5f, 30.0f);
        ImGui::DragFloat("出現の輪 (m)", &summonRingRadius, 0.05f, 0.2f, 5.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("砂の槍 (砂の守護者)"))
    {
        ImGui::DragFloat("予備動作 (s)", &spearWindup, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("長さ (m)", &spearLength, 0.5f, 2.0f, 60.0f);
        ImGui::DragFloat("速度 (m/s)", &spearSpeed, 0.5f, 1.0f, 80.0f);
        ImGui::DragFloat("道筋の輪の半径 (m)", &spearLaneRadius, 0.05f, 0.2f, 5.0f);
        ImGui::DragFloat("道筋の輪の間隔 (m)", &spearLaneSpacing, 0.05f, 0.5f, 10.0f);
        ImGui::DragFloat("跳んで避けられる高さ (m)", &spearDodgeHeight, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("ダメージ (基礎)", &spearDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragInt("狂暴化時の本数", &spearLinesEnraged, 1, 1, 7);
        ImGui::DragFloat("扇の角度 (deg)", &spearFanDeg, 0.5f, 0.0f, 90.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("砂潜り奇襲 (砂の守護者)"))
    {
        ImGui::DragFloat("潜る時間 (s)", &burrowSinkTime, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("速度 (m/s)", &burrowSpeed, 0.1f, 1.0f, 40.0f);
        ImGui::DragFloat("最大移動時間 (s)", &burrowMaxTravel, 0.1f, 0.2f, 15.0f);
        ImGui::DragFloat("止まる距離 (m)", &burrowStopDist, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("予兆 (s)", &burrowWarn, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("飛び出し (s)", &burrowRiseTime, 0.05f, 0.05f, 2.0f);
        ImGui::DragFloat("半径 (m)", &burrowRadius, 0.05f, 0.5f, 10.0f);
        ImGui::DragFloat("ダメージ (基礎)", &burrowDamage, 0.5f, 0.0f, 500.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("大サソリ: 毒針 / 鋏の薙ぎ払い"))
    {
        ImGui::Text("毒の残り %.1f s", m_PoisonLeft);
        ImGui::DragFloat("毒針の予備動作 (s)", &stingWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("毒針の速度 (m/s)", &stingSpeed, 0.5f, 1.0f, 40.0f);
        ImGui::DragFloat("毒針の長さ (m)", &stingLength, 0.5f, 1.0f, 30.0f);
        ImGui::DragFloat("毒針の帯の幅 (m)", &stingWidth, 0.1f, 0.5f, 8.0f);
        ImGui::DragFloat("毒針の当たり半径 (m)", &stingHitRadius, 0.05f, 0.5f, 8.0f);
        ImGui::DragFloat("毒針のダメージ (基礎)", &stingDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("毒針後の硬直 (s)", &stingRest, 0.05f, 0.0f, 3.0f);
        ImGui::DragFloat("毒の持続時間 (s)", &stingPoisonTime, 0.1f, 0.0f, 30.0f);
        ImGui::SliderFloat("毒の減速 (走り x)", &stingPoisonSlow, 0.1f, 1.0f);
        ImGui::DragFloat("鋏の予備動作 (s)", &clawWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("鋏の半径 (m)", &clawRadius, 0.1f, 1.0f, 15.0f);
        ImGui::DragFloat("鋏の半角 (deg)", &clawHalfDeg, 1.0f, 10.0f, 90.0f);
        ImGui::DragFloat("鋏を跳んで避けられる高さ (m)", &clawDodgeHeight, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("鋏のダメージ (基礎)", &clawDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("鋏の後の硬直 (s)", &clawRest, 0.05f, 0.0f, 3.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("墓守の騎士: 鎖の引き寄せ / 復活"))
    {
        ImGui::Text("狂暴化 %s (強制 %s)", m_WasAlive ? "?" : "-", forceEnraged ? "はい" : "いいえ");
        ImGui::DragFloat("鎖の予備動作 (s)", &chainWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("鎖の扇の角度 (deg)", &chainFanDeg, 0.5f, 0.0f, 45.0f);
        ImGui::DragFloat("鎖の射程 (m)", &chainRange, 0.5f, 2.0f, 40.0f);
        ImGui::DragFloat("鎖の帯の幅 (m)", &chainWidth, 0.05f, 0.3f, 5.0f);
        ImGui::DragFloat("鎖のダメージ (基礎)", &chainDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("引き寄せて止める距離 (m)", &chainPullStop, 0.1f, 0.5f, 10.0f);
        ImGui::DragFloat("鎖の後の硬直 (s)", &chainRest, 0.05f, 0.0f, 3.0f);
        ImGui::TextDisabled("復活: StageDirector の bossLives / bossReviveDelay / bossReviveHpFrac (ステージの項目)");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("月下の狼人: 飛びかかり / 爪の三連 / 遠吠え"))
    {
        ImGui::Text("遠吠えの加速 残り %.1f s  狂暴化 %d", m_HowlHasteLeft, m_LastEnraged ? 1 : 0);
        ImGui::DragFloat("飛びかかりの予備動作 (s)", &pounceWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("飛びかかりの滞空時間 (s)", &pounceAirTime, 0.05f, 0.1f, 3.0f);
        ImGui::DragFloat("飛びかかりの高さ (m)", &pounceHeight, 0.1f, 0.0f, 15.0f);
        ImGui::DragFloat("飛びかかりの半径 (m)", &pounceRadius, 0.1f, 0.5f, 10.0f);
        ImGui::DragFloat("飛びかかりのダメージ (基礎)", &pounceDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("飛びかかりの後の硬直 (s)", &pounceRest, 0.05f, 0.0f, 3.0f);
        ImGui::DragFloat("爪の予備動作 (s)", &clawComboWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("爪の踏み込み速度 (m/s)", &clawDashSpeed, 0.5f, 1.0f, 40.0f);
        ImGui::DragFloat("爪の踏み込み距離 (m)", &clawDashLength, 0.5f, 1.0f, 30.0f);
        ImGui::DragFloat("爪の当たり半径 (m)", &clawComboHitRadius, 0.05f, 0.5f, 8.0f);
        ImGui::DragFloat("爪のダメージ (基礎)", &clawComboDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragInt("爪の回数", &clawComboCount, 1, 1, 9);
        ImGui::DragInt("狂暴化時の爪の回数", &clawComboCountEnraged, 1, 1, 9);
        ImGui::DragFloat("遠吠えの予備動作 (s)", &howlWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("遠吠えの加速時間 (s)", &howlHasteTime, 0.5f, 0.0f, 60.0f);
        ImGui::SliderFloat("遠吠え中の技の間隔 x", &howlGapMul, 0.1f, 1.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("砂嵐の魔神: 砂嵐召喚 / 炎の息 / 砂渡り / 砂の拳"))
    {
        DjinnTune& d = djinn;
        ImGui::Text("段階 %d  浮遊 %.2f m  砂旋 %d  ポーズ %.2f", m_Djinn.phase2 ? 2 : 1, m_Djinn.hoverBase, (int)m_Djinn.devils.size(), m_Djinn.pose);
        ImGui::SeparatorText("浮遊 (一段目)");
        ImGui::DragFloat("浮く高さ (m)", &d.hover, 0.05f, 0.0f, 6.0f);
        ImGui::DragFloat("着地にかかる時間 (s)", &d.landTime, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat2("保つ距離 最小 / 最大 (m)", &d.keepMin, 0.1f, 0.0f, 40.0f);
        ImGui::SeparatorText("砂嵐召喚");
        ImGui::DragInt("砂旋の数", &d.devilCount, 1, 1, 8);
        ImGui::DragInt("二段目の砂旋の数", &d.devilCountPhase2, 1, 1, 8);
        ImGui::DragFloat("詠唱時間 (s)", &d.devilCastTime, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("砂旋の予備動作 (s)", &d.devilWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("砂旋の寿命 (s)", &d.devilLife, 0.1f, 0.5f, 20.0f);
        ImGui::DragFloat2("輪の半径 開始 / 終了 (m)", &d.devilRadiusStart, 0.1f, 0.0f, 30.0f);
        ImGui::DragFloat("回転 (deg/s)", &d.devilSpinDeg, 1.0f, -360.0f, 360.0f);
        ImGui::DragFloat("最大速度 (m/s)", &d.devilMaxSpeed, 0.1f, 1.0f, 40.0f);
        ImGui::DragFloat("砂旋の当たり半径 (m)", &d.devilHitRadius, 0.05f, 0.2f, 6.0f);
        ImGui::DragFloat("砂旋のダメージ (基礎)", &d.devilDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("炎の息");
        ImGui::DragFloat("息の予備動作 (s)", &d.breathWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("息の持続時間 (s)", &d.breathTime, 0.05f, 0.1f, 10.0f);
        ImGui::DragFloat("息の半径 (m)", &d.breathRadius, 0.1f, 1.0f, 30.0f);
        ImGui::DragFloat("息の半角 (deg)", &d.breathHalfDeg, 0.5f, 5.0f, 90.0f);
        ImGui::DragFloat("息の追従速度 (deg/s)", &d.breathTurnDeg, 1.0f, 0.0f, 180.0f);
        ImGui::DragFloat("息のダメージ間隔 (s)", &d.breathTick, 0.01f, 0.05f, 2.0f);
        ImGui::DragFloat("息のダメージ (基礎)", &d.breathDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("砂渡り");
        ImGui::DragFloat("沈む時間 (s)", &d.shiftSink, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("砂渡りの速度 (m/s)", &d.shiftSpeed, 0.5f, 1.0f, 60.0f);
        ImGui::DragFloat("回り込む距離 (m)", &d.shiftBehind, 0.1f, 1.0f, 20.0f);
        ImGui::DragFloat("浮上する時間 (s)", &d.shiftRise, 0.05f, 0.05f, 3.0f);
        ImGui::SeparatorText("砂の拳 (二段目)");
        ImGui::DragFloat("拳の予備動作 (s)", &d.fistWindup, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("拳の半径 (m)", &d.fistRadius, 0.1f, 1.0f, 20.0f);
        ImGui::DragFloat("拳の半角 (deg)", &d.fistHalfDeg, 0.5f, 5.0f, 90.0f);
        ImGui::DragFloat("拳のダメージ (基礎)", &d.fistDamage, 0.5f, 0.0f, 500.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("骸の王: 呪いの玉 / 死者の目覚め / 影へ消える / 呪いの床"))
    {
        KingTune& k = king;
        ImGui::Text("玉 %d  呪いの床 %s 半径 %.1f 強さ %.2f", (int)m_King.orbs.size(), m_King.curse.active ? "オン" : "オフ", m_King.curse.radius, m_King.curse.strength);
        ImGui::DragFloat("浮く高さ (m)##king", &k.hover, 0.05f, 0.0f, 6.0f);
        ImGui::DragFloat2("保つ距離 最小 / 最大 (m)##king", &k.keepMin, 0.1f, 0.0f, 40.0f);
        ImGui::SeparatorText("呪いの玉");
        ImGui::DragFloat("玉の予備動作 (s)", &k.orbWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragInt("玉の数", &k.orbCount, 1, 1, 12);
        ImGui::DragInt("狂暴化時の玉の数", &k.orbCountEnraged, 1, 1, 16);
        ImGui::DragFloat("玉の扇の角度 (deg)", &k.orbFanDeg, 0.5f, 0.0f, 90.0f);
        ImGui::DragFloat("玉の速度 (m/s)", &k.orbSpeed, 0.1f, 0.5f, 20.0f);
        ImGui::DragFloat("玉の旋回 (deg/s)", &k.orbTurnDeg, 1.0f, 0.0f, 360.0f);
        ImGui::DragFloat("玉の寿命 (s)", &k.orbLife, 0.1f, 0.5f, 30.0f);
        ImGui::DragFloat("玉の当たり半径 (m)", &k.orbHitRadius, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("玉のダメージ (基礎)", &k.orbDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("死者の目覚め");
        ImGui::DragFloat("目覚めの予備動作 (s)", &k.raiseWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("死体を探す半径 (m)", &k.raiseRadius, 0.5f, 1.0f, 60.0f);
        ImGui::DragInt("起き上がる最大数", &k.raiseMax, 1, 0, 40);
        ImGui::DragInt("起き上がる最小数", &k.raiseMin, 1, 0, 40);
        ImGui::SeparatorText("影へ消える");
        ImGui::DragFloat("沈む時間 (s)", &k.stepSink, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("影の移動速度 (m/s)", &k.stepSpeed, 0.5f, 1.0f, 60.0f);
        ImGui::DragFloat("回り込む距離 (m)", &k.stepDist, 0.1f, 1.0f, 30.0f);
        ImGui::DragFloat("回り込む角度 (deg)", &k.stepTurnDeg, 1.0f, 0.0f, 180.0f);
        ImGui::DragFloat("浮上する時間 (s)", &k.stepRise, 0.05f, 0.05f, 3.0f);
        ImGui::SeparatorText("呪いの床");
        ImGui::DragFloat("床の予備動作 (s)", &k.curseWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("床の半径 (m)", &k.curseRadius, 0.1f, 1.0f, 20.0f);
        ImGui::TextDisabled("(見た目の BossCurseFloor.json は 7 m 用に作ってある)");
        ImGui::DragFloat("床の持続時間 (s)", &k.curseDuration, 0.1f, 0.5f, 30.0f);
        ImGui::SliderFloat("床の中の走り速度 x", &k.curseSlow, 0.0f, 1.0f);
        ImGui::DragFloat("縁での引き寄せ (m/s)", &k.cursePullEdge, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("中心での引き寄せ (m/s)", &k.cursePullCenter, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("床のダメージ間隔 (s)", &k.curseTick, 0.05f, 0.1f, 5.0f);
        ImGui::DragFloat("床の 1 回のダメージ (基礎)", &k.curseTickDamage, 0.5f, 0.0f, 200.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("石の守護獣: 急降下 / 石化の息 / 翼の突風 / 尾の薙ぎ払い"))
    {
        BeastTune& s = beast;
        ImGui::Text("段階 %d  浮遊 %.2f  翼 %.2f  回転 %.2f  石化 %.2f  石化の残り %.2f", m_Beast.phase2 ? 2 : 1, m_Beast.hoverBase, m_Beast.wing,
            m_Beast.spin, m_Beast.petrify, m_Beast.stoneLeft);
        ImGui::DragFloat("浮く高さ (m)##beast", &s.hover, 0.05f, 0.0f, 8.0f);
        ImGui::DragFloat("着地にかかる時間 (s)##beast", &s.landTime, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat2("保つ距離 最小 / 最大 (m)##beast", &s.keepMin, 0.1f, 0.0f, 40.0f);
        ImGui::DragFloat("羽ばたきの速さ (rad/s)", &s.flapSpeed, 0.1f, 0.0f, 20.0f);
        ImGui::SeparatorText("急降下");
        ImGui::DragFloat("急降下の予備動作 (s)", &s.diveWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("急降下の速度 (m/s)", &s.diveSpeed, 0.5f, 1.0f, 80.0f);
        ImGui::DragFloat("行き過ぎる距離 (m)", &s.diveOvershoot, 0.1f, 0.0f, 20.0f);
        ImGui::DragFloat2("急降下の長さ 最小 / 最大 (m)", &s.diveMinLength, 0.1f, 1.0f, 60.0f);
        ImGui::DragFloat("急降下の幅 (m)", &s.diveWidth, 0.05f, 0.2f, 10.0f);
        ImGui::DragFloat("急降下の当たり半径 (m)", &s.diveHitRadius, 0.05f, 0.2f, 10.0f);
        ImGui::DragFloat("滑空の高さ (m)", &s.diveLowHover, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("急降下のダメージ (基礎)", &s.diveDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("石化の息");
        ImGui::DragFloat("息の予備動作 (s)##beast", &s.breathWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("息の持続時間 (s)##beast", &s.breathTime, 0.05f, 0.1f, 10.0f);
        ImGui::DragFloat("息の半径 (m)##beast", &s.breathRadius, 0.1f, 1.0f, 30.0f);
        ImGui::DragFloat("息の半角 (deg)##beast", &s.breathHalfDeg, 0.5f, 1.0f, 89.0f);
        ImGui::DragFloat("息の追従速度 (deg/s)##beast", &s.breathTurnDeg, 1.0f, 0.0f, 180.0f);
        ImGui::DragFloat("息のダメージ (基礎)##beast", &s.breathDamage, 0.5f, 0.0f, 200.0f);
        ImGui::DragFloat("1 回あたりの石化", &s.petrifyPerHit, 0.01f, 0.0f, 1.0f);
        ImGui::SliderFloat("石化の減速", &s.petrifySlow, 0.0f, 1.0f);
        ImGui::DragFloat("石化の減り (/s)", &s.petrifyDecay, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("石化で動けない時間 (s)", &s.petrifyLockTime, 0.05f, 0.0f, 10.0f);
        ImGui::SliderFloat("石化で固まった時の走り x", &s.petrifyLockSlow, 0.0f, 1.0f);
        ImGui::SeparatorText("翼の突風");
        ImGui::DragFloat("突風の予備動作 (s)", &s.gustWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("突風の半径 (m)", &s.gustRadius, 0.1f, 1.0f, 40.0f);
        ImGui::DragFloat("突風の半角 (deg)", &s.gustHalfDeg, 0.5f, 1.0f, 89.0f);
        ImGui::DragFloat("突風のダメージ (基礎)", &s.gustDamage, 0.5f, 0.0f, 200.0f);
        ImGui::SeparatorText("尾の薙ぎ払い");
        ImGui::DragFloat("薙ぎ払いの予備動作 (s)", &s.sweepWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("薙ぎ払いの半径 (m)", &s.sweepRadius, 0.1f, 1.0f, 20.0f);
        ImGui::DragFloat("薙ぎ払いの時間 (s)", &s.sweepTime, 0.02f, 0.1f, 3.0f);
        ImGui::DragFloat("薙ぎ払いを跳んで避けられる高さ (m)", &s.sweepDodgeHeight, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("薙ぎ払いのダメージ (基礎)", &s.sweepDamage, 0.5f, 0.0f, 500.0f);
        ImGui::SeparatorText("天からの圧殺");
        ImGui::DragFloat("上昇する時間 (s)", &s.crushRise, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("上昇する高さ (m)", &s.crushHigh, 0.5f, 2.0f, 60.0f);
        ImGui::DragFloat("影が追う時間 (s)", &s.crushTrack, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("影の追従速度 (m/s)", &s.crushFollowSpeed, 0.1f, 0.0f, 30.0f);
        ImGui::DragFloat("影が止まる時間 (s)", &s.crushLock, 0.05f, 0.0f, 5.0f);
        ImGui::DragFloat("落下時間 (s)", &s.crushFall, 0.02f, 0.05f, 3.0f);
        ImGui::DragFloat("圧殺の半径 (m)", &s.crushRadius, 0.1f, 0.5f, 15.0f);
        ImGui::DragFloat("圧殺のダメージ (基礎)", &s.crushDamage, 0.5f, 0.0f, 500.0f);
        ImGui::DragFloat("圧殺の後の硬直 (s)", &s.crushRest, 0.05f, 0.0f, 5.0f);
        ImGui::SeparatorText("石羽の散弾");
        ImGui::Text("空中の羽根 %d", (int)m_Beast.shards.size());
        ImGui::DragFloat("散弾の予備動作 (s)", &s.shardWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragInt("羽根の数", &s.shardCount, 1, 1, 21);
        ImGui::DragInt("狂暴化時の羽根の数", &s.shardCountEnraged, 1, 1, 25);
        ImGui::DragFloat("羽根の角度間隔 (deg)", &s.shardSpacingDeg, 0.5f, 1.0f, 60.0f);
        ImGui::DragInt("斉射の回数", &s.shardVolleys, 1, 1, 6);
        ImGui::DragFloat("斉射の間隔 (s)", &s.shardVolleyGap, 0.05f, 0.1f, 3.0f);
        ImGui::DragFloat("羽根の速度 (m/s)", &s.shardSpeed, 0.5f, 1.0f, 60.0f);
        ImGui::DragFloat("羽根の射程 (m)", &s.shardRange, 0.5f, 2.0f, 60.0f);
        ImGui::DragFloat("羽根の当たり半径 (m)", &s.shardHitRadius, 0.05f, 0.05f, 3.0f);
        ImGui::DragFloat("羽根のダメージ (基礎)", &s.shardDamage, 0.5f, 0.0f, 200.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("流砂 (砂の守護者)"))
    {
        ImGui::DragFloat("予備動作 (s)", &sandWindup, 0.05f, 0.05f, 5.0f);
        ImGui::DragFloat("半径 (m)", &sandRadius, 0.1f, 1.0f, 30.0f);
        ImGui::DragFloat("持続時間 (s)", &sandDuration, 0.1f, 0.5f, 30.0f);
        ImGui::DragFloat("フェード (s)", &sandFadeTime, 0.05f, 0.05f, 5.0f);
        ImGui::SliderFloat("走り速度 x", &sandSlow, 0.0f, 1.0f);
        ImGui::DragFloat("縁での引き寄せ (m/s)", &sandPullEdge, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("中心での引き寄せ (m/s)", &sandPullCenter, 0.05f, 0.0f, 10.0f);
        ImGui::DragFloat("引き寄せない中心の半径 (m)", &sandDeadRadius, 0.05f, 0.0f, 5.0f);
        ImGui::TreePop();
    }
}
