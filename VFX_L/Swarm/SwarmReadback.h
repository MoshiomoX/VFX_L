// ============================================================
// SwarmReadback.h
// GPU → CPU の読み戻し（counter 以外）。どれも StagingRing で待たずに読む（数フレーム遅れ）。
//   ・出来事の環：誘発（タグ付きの弾が消えた場所）・敵の出来事（分裂・詠唱など）・ダメージの数字
//   ・様子：Boss・面の固定エリート・優先度なしの一番近い敵
//   ・累計の差分：プレイヤーが受けた打撃の向き・生まれた範囲の数・吸血で回復する量
// GPU 側の buffer は SwarmSystem が持つ（CS が書く）。ここは staging と、読んだ結果の取り出し待ちを持つ。
// ゲーム側は SwarmSystem::Readback() から Consume* / Get* で取り出す。
// ============================================================
#pragma once
#include "Swarm/StagingRing.h"
#include "Swarm/SwarmReadbackTypes.h"
#include "Swarm/SwarmProjectileTypes.h"
#include "Swarm/SwarmAreaTypes.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <array>
#include <cstdint>
#include <vector>

class SwarmReadback
{
public:
    // 生まれた範囲の数の累計の並び：[0] = カメラを揺らす範囲、[1 + vfxType] = GPU の VFX レシピ毎
    static constexpr uint32_t kAreaBirthSlots = 1 + Swarm::kAreaBirthKinds;
    static constexpr UINT kAreaBirthBytes = (UINT)(sizeof(uint32_t) * kAreaBirthSlots);
    static constexpr UINT kTriggerBytes = 16u + sizeof(Swarm::TriggerEvent) * Swarm::kMaxTriggerEvents;
    static constexpr UINT kEnemyEventBytes = 16u + sizeof(Swarm::EnemyEvent) * Swarm::kMaxEnemyEvents;
    static constexpr UINT kDamageTextBytes = 16u + sizeof(Swarm::DamageText) * Swarm::kMaxDamageTexts;

    // 毎フレーム写す GPU の buffer（SwarmSystem が持つ物）
    struct FrameSources
    {
        ID3D11Buffer* trigger = nullptr;
        ID3D11Buffer* enemyEvents = nullptr;
        ID3D11Buffer* damageTexts = nullptr;
        ID3D11Buffer* lifesteal = nullptr;
        ID3D11Buffer* nearestTarget = nullptr;
        ID3D11Buffer* playerHits = nullptr;
        ID3D11Buffer* areaBirths = nullptr;
    };

    bool Create(ID3D11Device* device);   // staging を作り、読んだ結果を空に戻す

    // ---- 写す（CopyResource だけ。待たない）----
    void CopyFrame(ID3D11DeviceContext* ctx, const FrameSources& src);    // Flush の終わり
    void CopyBossInfo(ID3D11DeviceContext* ctx, ID3D11Buffer* src);      // CompactCS の後（RenderOpaque）
    void CopyEliteInfo(ID3D11DeviceContext* ctx, ID3D11Buffer* src);     // SwarmEnemyKindList2CS の後

    // ---- 読む（一番古い staging が読めたら結果を更新。Flush の頭）----
    void ReadAll(ID3D11DeviceContext* ctx);

    // 全消し（KillAll）：まだ読んでいない写しは消す前の出来事なので、読めても位置 / 前回値を進めるだけで捨てる。
    // 取り出し待ちの物も捨てる
    void DiscardPending();

    // ---- 取り出し（ゲーム側）----
    // 誘発（タグ付きの弾が消えた場所）を全部取り出す
    void ConsumeTriggerEvents(std::vector<Swarm::TriggerEvent>& out);
    // 敵の出来事（スプリッターの死・術師の詠唱など。Swarm::EnemyEvent）を全部取り出す
    void ConsumeEnemyEvents(std::vector<Swarm::EnemyEvent>& out);
    // 新しく出たダメージの数字を全部取り出す
    void ConsumeDamageTexts(std::vector<Swarm::DamageText>& out);
    // Boss の数・HP・位置
    const Swarm::BossInfo& GetBossInfo() const { return m_BossInfo; }
    // Boss の様子の写しの通し番号。BossCopies = これまでに写した数、BossInfoSerial = 今の GetBossInfo が何番目の写しか。
    // 湧かせた時の BossCopies より大きい BossInfoSerial なら、湧かせた後の GPU の様子
    uint32_t BossCopies() const { return m_BossStaging.Copies(); }
    uint32_t BossInfoSerial() const { return m_BossStaging.LastReadSerial(); }
    // 面の固定エリートの槽・種類・HP・位置。serial は新しく読めた度に増える
    const Swarm::EliteInfoBlock& GetEliteInfo() const { return m_EliteInfo; }
    uint32_t GetEliteInfoSerial() const { return m_EliteInfoSerial; }
    // 吸血の印の付いた敵が前回から失った HP の合計（取り出して 0 に戻す）
    float ConsumeLifesteal();
    // 優先度なしで一番近い敵（突風・アイススパイクの線のような近距離の範囲が狙う。杖の狙い = GetAimTarget は
    // Boss / エリートを優先する）。居なければ false
    bool GetNearestEnemy(DirectX::SimpleMath::Vector3& pos, float& dist) const;
    // プレイヤーの 10m 以内（水平）に居る、狙える敵の数（スマートカメラが引く量に使う）
    uint32_t GetNearEnemyCount() const { return m_CloseNearCount; }
    // プレイヤーが受けた打撃（ノックバック用）を取り出して 0 に戻す。
    // dir = 「敵 / 爆心 → プレイヤー」の単位ベクトルの和（XZ）、count = 回数
    struct PlayerHits { DirectX::SimpleMath::Vector2 meleeDir, blastDir, spikeDir, windDir; uint32_t melee = 0, blasts = 0, spikes = 0, winds = 0; };   // spikes = トゲ玉、winds = 砂旋
    PlayerHits ConsumePlayerHits();
    // 前回からの間に出た「カメラを揺らす範囲」（爆発・光線。AreaProfile::cameraShake）の数
    uint32_t ConsumeShakeAreas();
    // 前回からの間に GPU で生まれた範囲の数を VFX レシピ（Area::vfxType）毎に out へ足して 0 に戻す（音用）
    void ConsumeAreaBirths(std::array<uint32_t, Swarm::kAreaBirthKinds>& out);

private:
    void ReadTriggerEvents();
    void ReadEnemyEvents();
    void ReadDamageTexts();
    void ReadBossInfo();
    void ReadEliteInfo();
    void ReadPlayerHits();
    void ReadAreaBirths();
    void ReadLifesteal();
    void ReadNearestTarget();

    ID3D11DeviceContext* m_Context = nullptr;   // ReadAll の間だけ

    // 出来事の環：GPU 上で総数が永久に累積、CPU は読み終えた総数を覚える
    StagingRing m_TriggerStaging;
    uint32_t m_TriggerRead = 0;
    std::vector<Swarm::TriggerEvent> m_TriggerEvents;   // 読んだが、まだ誰も取り出していない物
    StagingRing m_EnemyEventStaging;
    uint32_t m_EnemyEventRead = 0;
    std::vector<Swarm::EnemyEvent> m_EnemyEvents;
    StagingRing m_DamageTextStaging;
    uint32_t m_DamageTextRead = 0;
    std::vector<Swarm::DamageText> m_DamageTexts;

    // 様子（読めなければ前回の値のまま）
    StagingRing m_BossStaging;
    Swarm::BossInfo m_BossInfo;
    StagingRing m_EliteStaging;
    Swarm::EliteInfoBlock m_EliteInfo;
    uint32_t m_EliteInfoSerial = 0;
    StagingRing m_NearestTargetStaging;
    DirectX::SimpleMath::Vector3 m_NearestTargetPos;
    float m_NearestTargetDist = 1.0e30f;
    uint32_t m_CloseNearCount = 0;

    // 累計の差分（前回読んだ累計を基準に、増えた分を取り出し待ちへ足す。基準は戻さない）
    StagingRing m_PlayerHitStaging;
    Swarm::PlayerHitInfo m_LastPlayerHits;
    PlayerHits m_PendingPlayerHits;
    StagingRing m_AreaBirthStaging;
    std::array<uint32_t, kAreaBirthSlots> m_LastAreaBirths = {};
    uint32_t m_PendingShakes = 0;
    std::array<uint32_t, Swarm::kAreaBirthKinds> m_PendingAreaBirths = {};
    StagingRing m_LifestealStaging;
    uint32_t m_LifestealLast = 0;
    bool  m_LifestealSeen = false;
    float m_LifestealPending = 0.0f;
};
