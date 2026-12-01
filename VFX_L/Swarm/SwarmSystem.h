// ============================================================
// SwarmSystem.h
// 雑魚・投射物・経験値オーブを GPU 上で回すシステム。
//
// GPUParticleSystem と同じ形をしている:
//   CPU は「生成したい物」を溜め、Flush で一度だけ GPU へ流す。
//   位置や HP の真実は GPU 上にしか無く、CPU は読み戻さない。
//   例外は counter だけ（16 バイト、ring buffer で非同期にリードバック）。
//
// 粒子との違いは2つ:
//   1. 固定ステップを内部で回す（gameplay の結果が dt に依存しないように）
//   2. 少量のリードバックチャンネルを持つ（湧き制御とプレイヤーの被弾に要る）
//
// 弾は「核」でしかない（位置 + 判定）。見た目は全部粒子。
//   SwarmEmitCS が弾の位置から粒子を発射し、粒子システムが描く。
//   弾自身の描画経路は持たない。
//
// 対象外:
//   プレイヤーとエリート（EliteTag）は CPU の Registry に残る。
//   異種で少数、操作感とデバッグが要る物は GPU に載せない。
//   接点は「プレイヤーの位置を毎フレーム上げる」だけ。
// ============================================================
#pragma once
#include "Swarm/SwarmTypes.h"
#include "Swarm/SwarmEnemyDrawCBs.h"
#include "Swarm/StagingRing.h"
#include "Swarm/SwarmVFXTable.h"
#include "Swarm/FlowField.h"
#include "VFX_Editor/VFXIdFwd.h"
#include "Graphics/Light/LightTypes.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <future>
#include <memory>
#include <vector>
#include <array>

class Model;
class Mesh;
class Material;
class Texture;
class ComputeShader;
class GPUParticleSystem;
class GridWorld;
class VertexShader;
class PixelShader;
class CameraBase;
class SwarmGroundMarks;
class SwarmEnemyOverlay;
class SwarmKindProps;
class SwarmListLooks;
class SwarmReadback;
class SwarmWindSources;
class SwarmOrbLooks;
class SwarmGroundEmit;
class SwarmBeamTargets;
class SwarmCorpses;
struct SwarmDrawInputs;
class SwarmSystem
{
public:
    SwarmSystem();
    ~SwarmSystem();   // 部品（unique_ptr）の中身が見える .cpp で消す

    // 粒子システムを借りる（発射先）。Initialize の前に呼ぶ
    void SetParticleSystem(GPUParticleSystem* ps) { m_Particles = ps; }

    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void Render(CameraBase* camera, const LightBuffer& light);   // = RenderOpaque + RenderOverlay
    // トゥーンのアウトラインを間に挟むため 2 つに分けてある：
    //   RenderOpaque  = 雑魚・砕け散り・経験値オーブ（深度を書く。点光源を PS に bind したまま返る）
    //   RenderOverlay = 液面・足元の影・警告の輪・HP バー（深度は読むだけ。最後に点光源を外す）
    void RenderOpaque(CameraBase* camera, const LightBuffer& light);
    void RenderOverlay(CameraBase* camera, const LightBuffer& light);
    void Shutdown();

    // 地形は変わらないので起動時に1回だけ上げる。
    // Regenerate した時はもう一度呼ぶこと
    void UploadTerrain(const GridWorld& grid);
    // 通行マップだけを上げ直してフローフィールドを作り直させる（置物の下を塞ぐ / 開けた箱の下を戻す時）。
    // 空間ハッシュ・高さ場・向き表の buffer はそのまま。格子の寸法が UploadTerrain の時と違えば UploadTerrain で全部作り直す
    void RefreshWalkable(const GridWorld& grid);
    // 雑魚が壁を登る（SwarmSystemClimb.cpp）：速さは GetKindParams().climbSpeed、登れる障害物は GridWorld::SetClimb

    // VFXDatabase からレシピ表を作る。ItemDatabase / VFXDatabase の後に1回
    bool BuildVFXTable();

    void RenderDebug(CameraBase* camera);

    // GPU の範囲（弾の命中）が出した連番画像（Sprite entry）。不透明物の後・粒子の前に呼ぶ
    void RenderSprites(CameraBase* camera);
    // GPU の弾が引く帯（VFX の Trail entry）。RenderSprites の直後に呼ぶ（加算、深度は読むだけ）
    void RenderProjTrails(CameraBase* camera);

    // ---- 雑魚に付いて描く部品（中身はそれぞれのクラス）----
    // 地面の予告の印（自爆兵・隕石・警告の輪、突進の帯）。警告の輪は SetWarnCircles で毎フレーム渡す
    SwarmGroundMarks& GroundMarks() { return *m_GroundMarks; }
    // 頭上の HP バーと足元の丸い影
    SwarmEnemyOverlay& EnemyOverlay() { return *m_EnemyOverlay; }
    // 盾兵の盾・トゲ玉の体・砂潜りの砂の山・凍った敵の氷
    SwarmKindProps& KindProps() { return *m_KindProps; }

    // ---- 地面と砂旋から出す粒子（草の火・陽炎・舞う砂・砂旋の砂埃。中身は SwarmGroundEmit）----
    // 砂旋そのものは描かない。見えるのは足元の砂埃と、風源の表（Wind().tornado）で草 / 落ち葉 / 粒子が巻かれる所だけ
    SwarmGroundEmit& GroundEmit() { return *m_GroundEmit; }

    // ---- 局所の風源の表（砂旋・渦・CPU の突風。中身は SwarmWindSources）----
    SwarmWindSources& Wind() { return *m_Wind; }
    const SwarmWindSources& Wind() const { return *m_Wind; }

    // ---- 経験値オーブの見た目（自発光の宝石と吸い寄せ中の尾。中身は SwarmOrbLooks）----
    SwarmOrbLooks& OrbLooks() { return *m_OrbLooks; }

    // ---- 死んだ敵の砕け散り（ブロックが砕けて飛び散る。中身は SwarmCorpses）----
    SwarmCorpses& Corpses() { return *m_Corpses; }

    // ---- 液溜まり（Liquid entry を持つレシピの範囲。Render の中、オーブの後・丸い影の前）----
    // 見た目は VFX の json の Liquid entry（VFXLiquidDef）。ここは描くかどうかだけ
    bool liquids = true;
    // CPU の経路（VFXLiquidRenderer）に地形を渡す用。戦闘シーンが毎フレーム SetTerrain に入れる
    ID3D11ShaderResourceView* GetHeightSRV() const { return m_HeightSRV.Get(); }
    const Swarm::FrameCB& GetFrameCB() const { return m_CachedFrameCB; }

    // 雑魚の歩きアニメの再生速度（部品アニメがある時だけ効く。移動速度と足の運びを合わせる調整用）
    float enemyWalkAnimRate = 1.0f;

    // ---- CPU 側から生成を依頼する（Flush でまとめて反映）----
    // kind: Swarm::kEnemyKindMob / kEnemyKindBomber
    // yaw : 向き（rad、+Z が 0）。砂旋（kEnemyKindTornado）はこの向きへ飛ぶ。他の種類は AI が上書きする
    void SpawnEnemy(const DirectX::SimpleMath::Vector3& pos, float hp, float moveSpeed,
        uint32_t kind = Swarm::kEnemyKindMob, float yaw = 0.0f);
    // motion  : SetMotions で上げた表の番号（0 = 直進）
    // mirror  : 曲線を左右反転して撃つ（交互撃ち・乱数撃ちは呼ぶ側が決める）
    // 曲線の型では vel の「速さ」だけが使われ、向きは曲線が決める。
    // 捕捉する敵は杖の狙いの 1 体（GetAimTarget と同じ相手）
    // triggerTag : この弾が消えたら誘発できる上級魔法（杖の spells の添字の bit）。0 = 無し
    // spawnAtPos : Drop 型だけ。pos を着弾点にする（誘発の隕石。杖の狙いを捕捉しない）
    // areaDamageMul / areaDurationMul : この弾が命中・着弾で出す範囲の威力 / 持続に掛ける
    //   （魔法威力の能力アップ・魔力解放中の弾。持続は「持続する範囲」だけ伸びる。Swarm::PackSpawnBoost）
    void SpawnProjectile(VFXId vfx,
        const DirectX::SimpleMath::Vector3& pos,
        const DirectX::SimpleMath::Vector3& vel,
        float damage, float radius, float lifetime,
        uint32_t motion = 0, bool mirror = false,
        uint32_t triggerTag = 0, bool spawnAtPos = false,
        float areaDamageMul = 1.0f, float areaDurationMul = 1.0f,
        uint32_t roll = 0,   // 曲線の横ずれの回転（0〜127 = 0〜360 度。ProjectileProfileDB::NextRoll）
        uint32_t chainCount = 0,    // 連鎖のルーン: 当たった後に近くの別の敵へ跳ぶ回数（依頼の SpawnProjExtra.chains で渡す）
        uint32_t fanIndex = 0);     // 出口魔法の扇の何発目か。1 以上は杖の狙いではなく自分の向きの敵を捕捉する

    // 一斉起爆:次のステップで全部の弾を消し、それぞれの場所に範囲 areaDef を出す（Drop / Lob 型は除く）。
    // 弾が消えた扱いなので、タグ付きの弾は誘発も起こす
    void DetonateProjectiles(uint32_t areaDef) { m_DetonateArea = areaDef; }

    // ダメージの数字の出し方（SwarmDamageTextCS）。merge = 同じ敵への連続ヒットをこの秒数まとめて 1 つに
    struct DamageTextSettings { bool enabled = true; float merge = 0.12f; float poisonMerge = 0.5f; };   // poisonMerge = 毒素の削り（細かい）はこの秒数まとめる
    DamageTextSettings damageText;

    // ---- 描画リスト毎の皮と飾り（面の Boss・遺跡の敵・エリート。中身は SwarmListLooks）----
    SwarmListLooks& ListLooks() { return *m_ListLooks; }
    // 飾りを作る側は GetEnemyModel() の部品の寸法（Model::SubMesh の boundsMin / Max・nodeName）を見る。
    // 部品の付け根（焼いた姿勢のノードの原点 = 首・肩・股）。焼いた歩きの姿勢では腕が振れているので、
    // 肩当てはバウンディングボックスでなくこの点に合わせる
    DirectX::SimpleMath::Vector3 GetPartPivot(uint32_t part) const
    {
        return (part < 8) ? DirectX::SimpleMath::Vector3(m_PartPivots[part].x, m_PartPivots[part].y, m_PartPivots[part].z)
                          : DirectX::SimpleMath::Vector3::Zero;
    }

    // 運動表を丸ごと差し替える。添字がそのまま SpawnProjectile の motion。
    // 飛んでいる弾も次のステップから新しい値で動く（エディタで調整中の反映用）
    void SetMotions(const std::vector<Swarm::Motion>& motions);

    // ---- 範囲攻撃（爆発・法環）----
    // CPU から 1 個出す（Flush でまとめて反映）。
    // tickTimer = 0 なら出た最初のステップで 1 回目のダメージが入る。
    // 単発は tickInterval を duration より長くしておけば 1 回しか tick しない。
    // vfxType は 0 のままにする：CPU から出した範囲の見た目は CPU 側で VFX を再生する
    void SpawnArea(const Swarm::Area& area);

    // 雛形の表を丸ごと差し替える。添字が Motion::hitArea。0 番は「無し」なので中身は使われない。
    // 弾が命中した場所に GPU が自分で範囲を出す時に引く
    void SetAreaDefs(const std::vector<Swarm::AreaDef>& defs);

    // 範囲を全部消す
    void ClearAreas();

    // ---- 毎フレーム ----
    // UpdateGameplay の末尾、粒子の Flush より前に呼ぶ。
    // 中で固定ステップを回すので、渡すのは実 dt でよい。
    // totalTime は発射の乱数 seed 用
    void Flush(const DirectX::SimpleMath::Vector3& playerPos,
        float playerRadius, bool playerAlive, float dt, float totalTime);

    // 雑魚の見た目（焼いた静的メッシュ。デバッグ表示用）
    std::shared_ptr<Model> GetEnemyModel() const { return m_EnemyModel; }

    // 弾・範囲の点光源を PointLightManager のリストへ追記する。
    // CPU 側の光（VFX の Light entry）を積み終えた後、描画の前に呼ぶ
    void CollectLights();

    // ---- リードバック結果（1〜2 フレーム古い。用途上それで困らない）----
    const SwarmCounters& GetCounters() const { return m_Counters; }
    // counter 以外の読み戻し（Boss・エリートの様子、誘発・敵の出来事・ダメージの数字、被弾の向き、吸血など。SwarmReadback.h）
    SwarmReadback& Readback() { return *m_Readback; }
    const SwarmReadback& Readback() const { return *m_Readback; }

    // 遠くの雑魚の LOD（Swarm/SwarmSystemLod.cpp）：普通の雑魚の一覧をカメラからの距離で二つに分け、
    // 遠い方は部品を 1 つに合わせた網を 1 回で描く（部品アニメの表を読まず、VS の揺れで歩く）。
    // 起動時 VFXL_SWARM_LOD=<m> で距離、=off で無効（TEMP-TEST、比べる用）
    struct LodSettings
    {
        bool  enabled = true;
        float distance = 25.0f;   // m。これより遠い雑魚が遠い方
    } lod;
    bool HasLod() const { return m_LodMesh != nullptr; }
    // 合わせた網の頂点数・三角形数と、部品毎の網の合計（面板・比べる用）
    uint32_t LodMergedIndexCount() const { return m_LodIndexCount; }
    uint32_t LodPartDraws() const { return m_LodPartDraws; }
    Swarm::AICB& GetAIParams() { return m_CachedAICB; }
    // フローフィールド（探索範囲などの定数。次にプレイヤーのマスが変わった時の作り直しから効く）
    FlowField& GetFlowField() { return m_Flow; }
    // プレイヤーが同じマスに居ても次のフレームで作り直す（定数を変えた時）
    void RequestFlowRebuild() { m_FlowRequestX = m_FlowRequestZ = -1; }
    // 敵の種類ごとの定数と毎フレームの指示（次の固定ステップ / 次の描画から効く）。blastArea は呼ぶ側が AreaProfileDB から入れる
    Swarm::KindCB& GetKindParams() { return m_CachedKindCB; }
    // プレイヤーが受けた累計ダメージを取り出して 0 に戻す
    float ConsumePlayerDamage();
    // 磁石: seconds の間、場の経験値オーブを全部吸い寄せ始める（OrbCB の吸い寄せ半径を場全体にする）
    void MagnetAllOrbs(float seconds = 0.3f) { m_MagnetTimer = (std::max)(m_MagnetTimer, seconds); }
    // 出口魔法の弾の色：tag の bit ごとの色（rgb）と混ぜる割合（a）。bit の割り当ては TriggerBits
    void SetCarryColors(const DirectX::SimpleMath::Vector4* colors) { std::copy(colors, colors + 32, m_CarryColors); }
    // TEMP-TEST: 敵の池と状態を丸ごと読み戻す（Map で止まる。自動テストの検証だけ。毎フレーム呼ばない）
    bool DebugReadEnemies(std::vector<Swarm::Enemy>& outEnemies, std::vector<uint32_t>& outStates,
        std::vector<Swarm::EnemyExtra>* outExtras = nullptr,    // outExtras: 種類（soak 自動テスト）
        std::vector<DirectX::SimpleMath::Vector4>* outStatus = nullptr);   // outStatus: 減速・凍結（enemyStatus）
    // 光線（カプセル型の範囲）: チャンネル ch の起点 / 終点 / 半径を次の固定ステップから効かせる。
    // 範囲そのものは SpawnArea（flags に kAreaCapsule、beamChannel = ch）で出す。
    // active = false にすると GPU 側の範囲が次のステップで消える
    void SetBeam(uint32_t ch, const DirectX::SimpleMath::Vector3& start, const DirectX::SimpleMath::Vector3& end,
        float radius, bool active);
    // 光線の標的（捕まえた敵を追う・乗り換える・連鎖の跳ぶ先。中身は SwarmBeamTargets）
    SwarmBeamTargets& BeamTargets() { return *m_BeamTargets; }

    // 凍った池の上で体を持ち上げる。WaterSurface::GetIceSRV / GetPondTopSRV（null = 無し）。Flush の前に毎フレーム
    void SetIceMaps(ID3D11ShaderResourceView* ice, ID3D11ShaderResourceView* pondTop);
    // 燃えている草の上の敵へのダメージ。fireMap = GrassFireField::GetSRV（null = 無し）。Flush の前に毎フレーム
    void SetGrassFireDamage(ID3D11ShaderResourceView* fireMap, const DirectX::SimpleMath::Vector2& origin,
        const DirectX::SimpleMath::Vector2& size, float damage, float tick);
    // 範囲の池（GrassFireField が熱源として読む。SRV なので CS の UAV と同じフレームで使わない所で）
    ID3D11ShaderResourceView* GetAreaSRV() const { return m_AreaSRV.Get(); }
    ID3D11ShaderResourceView* GetAreaStateSRV() const { return m_AreaStateSRV.Get(); }
    // 同上（草の踏み跡と落ち葉）：カプセル（光線）の終点、雑魚の池 / 状態 / 種類
    ID3D11ShaderResourceView* GetAreaEndSRV() const { return m_AreaEndSRV.Get(); }
    ID3D11ShaderResourceView* GetEnemySRV() const { return m_EnemySRV.Get(); }
    ID3D11ShaderResourceView* GetEnemyStateSRV() const { return m_EnemyStateSRV.Get(); }
    ID3D11UnorderedAccessView* GetEnemyStatusUAV() const { return m_EnemyStatusUAV.Get(); }   // 氷の上の雑魚（WaterStirCS）
    ID3D11ShaderResourceView* GetEnemyExtraSRV() const { return m_EnemyExtraSRV.Get(); }

    // ---- ImGui 表示用 ----
    const SwarmVFXTable& GetVFXTable() const { return m_VFX; }
    int GetPendingEnemySpawns() const { return (int)m_PendingEnemies.size(); }
    int GetPendingProjSpawns()  const { return (int)m_PendingProjectiles.size(); }
    int GetLastSubSteps()       const { return m_LastSubSteps; }
    double GetFlushMs()         const { return m_FlushMs; }
    uint32_t GetTotalRequested()  const { return m_TotalRequested; }
    uint32_t GetTotalDispatched() const { return m_TotalDispatched; }
    uint32_t GetTotalSteps()      const { return m_TotalSteps; }
    // 溢れ分の湧き。GPU が遠い雑魚を1体選んでこの内容へ上書きする（枠を消費しない）


    void RecycleEnemy(const Vector3& pos, float hp, float moveSpeed,
        uint32_t kind = Swarm::kEnemyKindMob);
    void SetRecycleMinDist(float d) { m_RecycleMinDist = d; }
    float ConsumeExp();

    // GPU 上の雑魚・弾・オーブを全部消す（地形の作り直し用）。
    // state を DEAD にするだけ。counter は触らない（累積値の差分が狂う）。
    // まだ届いていない環の出来事（分裂・誘発・数字・吸血・生まれた範囲）と取り出し待ちの物は捨てる
    void KillAll();
    // KillAll を呼んだ回数（CPU で敵を追っている物が「全部消された」を知る）
    uint32_t GetKillAllCount() const { return m_KillAllCount; }

    // 弾だけ消す（負荷テストのリセット用）
    void ClearProjectiles();

    // 杖の狙い（優先度付き：近くの雑魚 → Boss → エリート → 距離順。SwarmAimKeyDist）。
    // リードバックなので 1〜2 フレーム古い。無ければ false。優先度なしの一番近い敵は Readback().GetNearestEnemy
    bool GetAimTarget(Vector3& pos, Vector3& vel, float& dist) const
    {
        const auto& c = GetCounters();
        if (c.aliveEnemies == 0 || c.aimDist >= 1e29f) return false;   // 生きた雑魚が居なければ目標無し（同じ写しの値同士）
        pos = { c.aimPos[0], c.aimPos[1], c.aimPos[2] };
        vel = { c.aimVel[0], c.aimVel[1], c.aimVel[2] };
        dist = c.aimDist;
        return true;
    }
private:

    // ================================================================
    // 初期化・Flush の内訳・借り物
    // ================================================================
    // --- 生成 ---
    bool CreateBuffers(ID3D11Device* device);
    bool LoadShaders(ID3D11Device* device);
    // 雑魚の見た目: 骨付き FBX の 1 フレームを焼いた静的メッシュ（駄目ならカプセル）
    std::shared_ptr<Model> BuildEnemyModel(ID3D11Device* device);

    // --- Flush の内訳 ---
    void UploadFrameCB(const DirectX::SimpleMath::Vector3& playerPos,
        float playerRadius, bool playerAlive);
    void UploadSpawns();          // 溜めた生成依頼を GPU へ
    void DispatchStep();          // 固定ステップ 1 回分の CS 群
    void DispatchEmit(float dt, float totalTime);   // 弾から粒子を発射
    void DispatchSprites(float dt);                  // 範囲の連番画像：古い物を進めて、生まれた範囲の分を始める
    void DispatchProjTrails();                       // 弾の帯：槽ごとの位置の環を進める（固定ステップ、弾の積分の直後。SwarmSystemTrail.cpp）
    void RequestReadback();       // counter の copy を発行

    ID3D11Device* m_Device = nullptr;
    ID3D11DeviceContext* m_Context = nullptr;
    GPUParticleSystem* m_Particles = nullptr;

    // ================================================================
    // 敵の槽ごとの buffer（本体・生死・種類・状態など。添字はどれもスロット番号）
    // 本体バッファは UAV で CS が書き、SRV で他の CS が読む。
    // 同じ資源を UAV と SRV に同時に繋げない。各 dispatch の後で必ず UAV を外すこと
    // ================================================================
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemySRV;

    // ============================================================
    // 生死フラグ（本体とは別バッファ）
    // SM5.0 の原子操作は RWBuffer<uint> にしか使えないため、
    // スロットの取り合いに要る state だけを切り出している。
    // 本体と同じ index が同じ個体を指す
    // ============================================================
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyStateBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyStateUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyStateSRV;

    // 雑魚の種類と自爆兵の導火線（Swarm::EnemyExtra、スロットと同じ添字）。
    // SpawnEnemyCS / RecycleCS が書き、ContactCS が導火線を進める。AI・Compact・VS が読む
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyExtraBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyExtraUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyExtraSRV;

    // 敵の状態（float4、スロットと同じ添字。Swarm::kAnimFreezeRequest の説明）。
    // xy = 毒の池の減速（残り秒・強さ）：AreaDamageCS が tick の度に書き、AICS が速度に掛けて数え下げる。
    // zw = 凍結（アイスランス）：AICS が HitCS の依頼から入れて数え下げる。VS / ContactCS が読む。
    // Spawn / Recycle で 0 に戻す
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyStatusBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyStatusUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyStatusSRV;
    // 吹き飛ばし（突風）：float4 = 速度 xz・残り秒。AreaDamageCS が書き、MoveCS がそのステップの移動に足して減らす。本体の横に持つ
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyPushBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyPushUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyPushSRV;
    // 毒素（毒沼）：float2 = 残りダメージ・毎秒の削り。
    // AreaDamageCS が範囲の tick で盛って毎ステップ削る（倒した時の扱いは範囲ダメージと同じ）。VS が緑に染める。Spawn / Recycle で 0
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyPoisonBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyPoisonUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyPoisonSRV;
    // 被弾の記録（Swarm::EnemyHitInfo：最後の命中の属性・吸血の印、とどめの属性、剣・氷の範囲が最後に当たった時刻）。
    // HitCS / AreaDamageCS が書き、DamageTextCS（数字の色・吸血）と AreaDamageCS が読む。Spawn / Recycle で 0
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyHitInfoBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyHitInfoUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyHitInfoSRV;
    // トゲ玉の向き（四元数）：MoveCS が毎ステップ実際に進んだ分の転がりを掛け足し、SwarmSpikeBallVS が読む。
    // 0 = まだ転がっていない（槽毎の決まった姿勢）。向きに意味は無いので生成 / 転送で戻さない
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyRollBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyRollUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyRollSRV;

    // 壁を登っている状態（float4 per slot：x 登っている秒（0 = 登っていない）、y 登る先の上面、zw 向き）。MoveCS だけが読み書き
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EnemyClimbBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyClimbUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_EnemyClimbSRV;

    // 生成時の hp（固定小数、スロット毎）。SpawnEnemyCS / RecycleCS が書き、バーの VS が割る。
    // Enemy 本体（48B）に場所が無いので横に持つ
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_EnemyMaxHpBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyMaxHpUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyMaxHpSRV;

    // ---- 敵の生成と転送 ----
    // 生成キュー：CPU が空きスロットを管理する（弾も同じ）。
    // consume buffer を使わないのは、CopyStructureCount が命令キューをフラッシュして固定のコストが乗るため
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_SpawnEnemyBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_SpawnEnemySRV;
    std::vector<Swarm::EnemySpawn> m_PendingEnemies;
    std::shared_ptr<ComputeShader> m_RecycleCS;
    std::vector<Swarm::EnemySpawn> m_PendingRecycles;
    std::vector<Swarm::EnemySpawn> m_EnemyUpload;     // 新規 + 転送を連結した一時領域
    float m_RecycleMinDist = 35.0f;
    // 転送の「誰が何番目を取ったか」用。dispatch 前に 0 にする
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_RecycleClaim;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_RecycleClaimUAV;

    // ---- 敵の CS（順序は DispatchStep が決める）----
    std::shared_ptr<ComputeShader> m_SpawnEnemyCS;     // Phase 3
    std::shared_ptr<ComputeShader> m_EnemyAICS;        // Phase 3: seek + separation + 回避
    std::shared_ptr<ComputeShader> m_ContactCS;        // Phase 4: 敵 vs プレイヤー
    std::shared_ptr<ComputeShader> m_EnemyMoveCS;
    std::shared_ptr<ComputeShader> m_EnemyPushCS;        // 重なり解消（積分の後）
    // 杖の狙いと優先度なしの一番近い敵をリードバック用に書き出す
    std::shared_ptr<ComputeShader> m_AimResolveCS;

    // ================================================================
    // 弾（本体・運動・誘発タグ・倍率・生成依頼・帯）
    // ================================================================
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ProjBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjSRV;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ProjStateBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjStateUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjStateSRV;

    // 弾スロット毎の誘発タグ（Swarm::TriggerEvent の説明）。SpawnProjCS が書き、ProjEndCS が消す
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ProjTagBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjTagUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjTagSRV;

    // 弾スロット毎の「出す範囲への倍率」（威力 12bit | 持続 12bit、Swarm::PackSpawnBoost）。
    // SpawnProjCS が書き、HitCS / ProjMoveCS が範囲を出す時に読む
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ProjBoostBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjBoostUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjBoostSRV;

    // 弾スロット毎の連鎖のルーン・貫通の状態（Swarm::ProjChain）。SpawnProjCS が書き、HitCS / ProjMoveCS が進める
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ProjChainBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjChainUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjChainSRV;

    // --- 投射物の運動 ---
    // path   : 投射物と同じ添字。GPU が組んだベジェ（CPU は触らない）
    // motion : 運動表。CPU から上げる（読み取り専用）
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_PathBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_PathUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_PathSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MotionBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_MotionSRV;

    // 生成依頼（生成キューは敵と同じ作り）
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_SpawnProjBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_SpawnProjSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_SpawnProjExtraBuffer;   // 依頼と同じ添字の Swarm::SpawnProjExtra
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_SpawnProjExtraSRV;
    std::vector<Swarm::SpawnProjExtra> m_PendingProjExtra;         // m_PendingProjectiles と並ぶ
    std::vector<Swarm::Projectile> m_PendingProjectiles;
    uint32_t m_DetonateArea = 0;   // 0 以外 = 次の ProjMoveCS で全部の弾をこの範囲に変える

    // ---- 弾の CS ----
    std::shared_ptr<ComputeShader> m_SpawnProjCS;      // 生成依頼を投射物の空きスロットへ
    std::shared_ptr<ComputeShader> m_ProjMoveCS;       // 投射物の積分
    std::shared_ptr<ComputeShader> m_ProjEndCS;        // タグ付きの弾が消えた場所を誘発の環へ（命中の直後）
    std::shared_ptr<ComputeShader> m_HitCS;            // Phase 4: 弾 vs 敵
    std::shared_ptr<ComputeShader> m_LightCollectCS;     // 弾の点光源を PointLightManager へ追記

    // ---- 弾の帯（Trail entry。SwarmSystemTrail.cpp）----
    // 弾の槽ごとに kTrailPoints 個の位置の環（粒子の帯と同じ ParticleTrail.hlsli）。
    // trailState = 環の書き込み位置 / 有効な点の数、trailAge = 槽が生きてからの秒（記録の時計）
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_ProjTrailPoints;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjTrailPointsUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjTrailPointsSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_ProjTrailState;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjTrailStateUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjTrailStateSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_ProjTrailAge;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ProjTrailAgeUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ProjTrailAgeSRV;
    std::shared_ptr<ComputeShader> m_ProjTrailCS;
    std::shared_ptr<VertexShader>  m_ProjTrailVS;
    std::shared_ptr<PixelShader>   m_ProjTrailPS;   // 粒子の帯と同じ ParticleTrailPS
    std::shared_ptr<Texture>       m_TrailWhite;    // テクスチャの無い style 用

    // ================================================================
    // 範囲攻撃（本体・雛形・連番画像・液溜まり）
    // ================================================================
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_AreaBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_AreaStateBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaStateUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaStateSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_AreaEndBuffer;      // 槽ごとのカプセルの終点（float4。AreaTickCS が書く）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaEndUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaEndSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_AreaDefBuffer;      // 雛形の表（CPU から書く）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaDefSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_SpawnAreaBuffer;    // 生成依頼
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_SpawnAreaSRV;
    std::vector<Swarm::Area> m_PendingAreas;

    // ---- 範囲の CS ----
    std::shared_ptr<ComputeShader> m_SpawnAreaCS;    // CPU の依頼を空きスロットへ
    std::shared_ptr<ComputeShader> m_AreaTickCS;     // 時計を進める・プレイヤーに追従・tick の判定（命中の直後）
    std::shared_ptr<ComputeShader> m_AreaDamageCS;   // tick した範囲の中の雑魚へダメージ
    std::shared_ptr<ComputeShader> m_AreaEmitCS;     // GPU が出した範囲（弾の命中）から粒子を発射
    std::shared_ptr<ComputeShader> m_AreaLightCollectCS; // 範囲の分
    float m_StepClock = 0.0f;   // AreaDamageCS の時計（KindCB::stepClock）。固定ステップごとに進める

    // ---- 範囲の連番画像（SwarmSprite.hlsli）----
    // 再生中の表は環（満杯なら一番古い物から上書き）。範囲が消えても再生は続く。
    // areaSeen = 範囲の槽ごとに前のフレームの timeLeft（asuint）。0xFFFFFFFF = 空・未見
    static constexpr uint32_t kMaxSprites = 1024;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_SpriteBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_SpriteUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_SpriteSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_AreaSeenBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaSeenUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaSeenSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_SpriteHead;       // 環の書き込み位置（RAW）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_SpriteHeadUAV;
    std::shared_ptr<ComputeShader> m_SpriteCS;
    std::shared_ptr<VertexShader>  m_SpriteVS;
    std::shared_ptr<PixelShader>   m_SpritePS;

    // ---- 液溜まり（Liquid entry）----
    // areaDirs   : 範囲を出した物が飛んでいた向き（xy = 単位 xz、w = 1 未読）。ProjMoveCS が書き、追跡が読んで w を消す
    // areaTrack: 槽ごとの (向き xz, 最初に見た時の残り時間, 前フレームの残り時間)。w <= 0 = 空。SwarmAreaTrackCS
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_AreaDirBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaDirUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaDirSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_AreaTrackBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaTrackUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AreaTrackSRV;
    std::shared_ptr<ComputeShader> m_AreaTrackCS;
    std::shared_ptr<VertexShader>  m_LiquidVS;   // SwarmLiquidVS
    std::shared_ptr<PixelShader>   m_LiquidPS;   // VFXLiquidPS（CPU の経路と同じ）
    void DispatchAreaTrack();
    void RenderLiquids(CameraBase* camera, const LightBuffer& light);

    // ================================================================
    // 経験値オーブ
    // ================================================================
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_OrbBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_OrbUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_OrbSRV;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_OrbStateBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_OrbStateUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_OrbStateSRV;

    // 本描画と尾の粒子
    std::unique_ptr<SwarmOrbLooks> m_OrbLooks;

    std::shared_ptr<ComputeShader> m_OrbCS;            // Phase 4: 経験値オーブの吸引・取得（DispatchStep の第 7 段）
    float m_MagnetTimer = 0.0f;   // MagnetAllOrbs の残り秒（> 0 の間 OrbMoveCS の吸い寄せ半径を場全体に）


    // ================================================================
    // 地形・空間ハッシュ・流れ場
    // ================================================================
    // --- 地形（起動時に1回。読み取り専用）---
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_TerrainBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_TerrainSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_HeightBuffer;      // 高さ場（GridWorld::Heights）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_HeightSRV;
    // 雑魚用の通行表・高さ場（SwarmSystemClimb.cpp）：登れる障害物のマスは通れて、その上面が高さ。
    // 雑魚の AI / 積分 / 押し合いだけがこれを見る（弾・経験球・描画は上の普通の物）
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MobTerrainBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_MobTerrainSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MobHeightBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_MobHeightSRV;
    void UploadMobTerrain(const GridWorld& grid);   // 上の 2 つを作り、流れ場の格子もこれにする
    ID3D11ShaderResourceView* MobTerrainSRV() const { return m_MobTerrainSRV ? m_MobTerrainSRV.Get() : m_TerrainSRV.Get(); }
    ID3D11ShaderResourceView* MobHeightSRV() const { return m_MobHeightSRV ? m_MobHeightSRV.Get() : m_HeightSRV.Get(); }

    // --- 雑魚の空間ハッシュ（地形と同じ格子。毎ステップ BinCS が詰め直す）---
    // cellCount[cell] = そのマスの活き数、cellItems[cell*CAP + k] = スロット番号。
    // AI の分離と PushCS の押し出しは 3x3 マスしか見ない（全対全をやめた）
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_CellCountBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_CellCountUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_CellCountSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_CellItemsBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_CellItemsUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_CellItemsSRV;
    static constexpr uint32_t kBucketCap = 32;   // = SwarmTerrain.hlsli の SWARM_BUCKET_CAP
    std::shared_ptr<ComputeShader> m_EnemyBinCS;         // 空間ハッシュ詰め（ステップ先頭）

    // --- 巡路（流れ場）---
    // CPU の FlowField がプレイヤーのマスへの向きをマス毎に持ち、GPU の AI が読む。
    // プレイヤーのマスが変わった時だけ作り直して Map で上げる（地形は静的）。
    // 作り直しは別スレッド（std::async）で作業用の場 m_FlowWorker に作らせ、出来たら m_Flow が結果を貰う
    // （300m のフィールドの全域は Debug で約 13ms。主スレッドで回すとマスを跨ぐ度に引っ掛かる）。
    // 走っている間にプレイヤーが更にマスを跨いだら、終わった後で最新のマスでもう一度作る
    FlowField m_Flow;
    FlowField m_FlowWorker;
    std::future<bool> m_FlowJob;
    int m_FlowRequestX = -1, m_FlowRequestZ = -1;   // 最後に作らせた目標マス
    void WaitFlowJob();                             // 走っている作り直しを待って捨てる（地形の差し替え・終了の前）
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_FlowBuffer;      // float2 × マス数（DYNAMIC）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_FlowSRV;
    void UpdateFlowField(const DirectX::SimpleMath::Vector3& playerPos);

    // ---- 外の場（草の火・池の氷）----
    // 参照を持つ（ComPtr）：持ち主が作り直しても（ステージ選択で WaterSurface::Build が池面の高さを作り直す）、次の PushWind で
    // 差し替えるまで古い view が生きている（裸のポインタだと同じフレームの描画が解放済みの view を bind して落ちる）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_FireMapSRV;   // GrassFireField の物
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_IceMapSRV;    // WaterSurface の物
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_PondTopSRV;

    // ================================================================
    // 描画リスト（雑魚の描画・種類ごとの一覧・皮と飾り・LOD・部品アニメ・種類ごとの見た目）
    // ================================================================
    // ---- 雑魚描画 ----
    std::shared_ptr<VertexShader> m_EnemyVS;      // SwarmEnemyVS（buffer から位置と向きを読む）
    std::shared_ptr<PixelShader>  m_EnemyPS;      // Shader/PS.hlsl をそのまま使う
    std::shared_ptr<Material>     m_EnemyMaterial;// VS/PS + 既定テクスチャの束ね役
    std::shared_ptr<Model>        m_EnemyModel;   // 雑魚共通のカプセル
    std::shared_ptr<ComputeShader> m_EnemyCompactCS;     // 活きスロットの一覧（描画の instance 数）

    // --- 雑魚描画の間接引数 ---
    // 4096 槽を毎フレーム全部 DrawInstanced すると頂点数がモデル × 4096 になる
    // （Minion 8.6k 頂点で 3500 万）。活きスロットだけ描くために
    // CompactCS → 種類毎の一覧、CopyStructureCount → args[種類][submesh].InstanceCount。
    // 種類はメッシュが同じでテクスチャだけ違うので、一覧毎に 1 回ずつ描く。
    // aliveList（全種類）は HP バー用
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_AliveListBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AliveListUAV;   // APPEND
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_AliveListSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_KindListBuffer[Swarm::kEnemyKinds];
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_KindListUAV[Swarm::kEnemyKinds];   // APPEND
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_KindListSRV[Swarm::kEnemyKinds];
    std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>> m_EnemyDrawArgs[Swarm::kEnemyKinds];  // submesh 毎（IndexCount が違う）
    bool CreateEnemyDrawArgs(ID3D11Device* device);
    // 描画リスト毎の皮と飾り（Boss・遺跡の敵・エリート）
    std::unique_ptr<SwarmListLooks> m_ListLooks;

    // ---- 遺跡の敵（中身は SwarmSystemRuins.cpp）----
    std::shared_ptr<ComputeShader> m_KindList2CS;     // 生きている一覧（呪いの鎧 / ガーゴイル / 死霊術師 / 骸骨 / 鎖の番人）
    bool LoadRuinsAssets(ID3D11Device* device);
    void DispatchKindLists2();

    // ---- 遠くの雑魚の LOD（SwarmSystemLod.cpp）----
    bool CreateLod(ID3D11Device* device);
    // 一覧を作った直後（RenderOpaque）。分けたら true（この時は雑魚の描画に近い方の一覧を使う）
    bool DispatchLodSplit(const DirectX::SimpleMath::Vector3& cameraPos);
    void CopyLodCounts();     // 近い方 → 雑魚の部品毎の間接引数、遠い方 → 合わせた網の間接引数
    void RenderLodFar();      // 遠い方を合わせた網で 1 回
    std::shared_ptr<ComputeShader> m_LodSplitCS;
    std::shared_ptr<Mesh> m_LodMesh;
    uint32_t m_LodIndexCount = 0;
    uint32_t m_LodPartDraws = 0;
    bool m_LodActive = false;   // このフレーム分けた
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_LodNearBuffer, m_LodFarBuffer, m_LodCountBuffer, m_LodFarArgs;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_LodNearUAV, m_LodFarUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_LodNearSRV, m_LodFarSRV, m_LodCountSRV;

    // --- 雑魚の部品アニメ（部品をノードで動かすモデルだけ。Kenney Blocky。CB の中身は SwarmEnemyDrawCBs.h）---
    Swarm::EnemyAnimCB m_EnemyAnim;
    const char* m_AnimClips[3] = { "", "", "" };   // 待機 / 歩き / 攻撃 のクリップ名（BuildEnemyModel が入れる）
    Microsoft::WRL::ComPtr<ID3D11Buffer>             m_PartAnimBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_PartAnimSRV;
    float m_AnimClock = 0.0f;
    // 焼いた姿勢（bakeClip の bakeFrac）と rootTransform から表を作る。失敗したら enabled = 0 のまま
    bool BuildEnemyPartAnim(ID3D11Device* device, const char* modelPath,
        const char* bakeClip, float bakeFrac, const DirectX::SimpleMath::Matrix& rootTransform,
        size_t partCount);

    // ---- 種類ごとの描画リスト（中身は SwarmSystemKinds.cpp）----
    // CompactCS は UAV が 8 本で埋まっているので、突撃兵・盾兵などの一覧は SwarmEnemyKindListCS が別に作る
    std::shared_ptr<ComputeShader> m_KindListCS;
    // トゲ玉：一覧は m_KindList* の外（雑魚のメッシュを描かないので描画リストの表に入れない）
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_SpikeBallListBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_SpikeBallListUAV;   // APPEND
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_SpikeBallListSRV;
    bool LoadKindAssets(ID3D11Device* device);       // LoadShaders の最後（雑魚のモデルの後）
    void DispatchKindLists();                        // CompactCS の直後（同じ描画の前準備）

    // ---- 雑魚に付いて描く部品（地面の印・HP バーと影・種類ごとの小物）----
    std::unique_ptr<SwarmGroundMarks>  m_GroundMarks;
    std::unique_ptr<SwarmEnemyOverlay> m_EnemyOverlay;
    std::unique_ptr<SwarmKindProps>    m_KindProps;
    // 部品に渡す GPU 資源の束（描く直前に作る）
    SwarmDrawInputs MakeDrawInputs(const DirectX::SimpleMath::Matrix& view, const DirectX::SimpleMath::Matrix& proj);

    // ================================================================
    // 死んだ敵の砕け散り（中身は SwarmCorpses。部品の付け根は敵の網と一緒にここで作る）
    // ================================================================
    std::unique_ptr<SwarmCorpses> m_Corpses;
    DirectX::SimpleMath::Vector4   m_PartPivots[8] = {};   // 部品の付け根（焼いた姿勢のノードの原点。BuildEnemyPartAnim）

    // ================================================================
    // 読み戻し（GPU → CPU。どれも StagingRing で 3 枚を輪転し、待たずに 2〜3 フレーム遅れで読む）
    // ================================================================
    // --- counter（CS が InterlockedAdd で書き、CPU がリードバック）---
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_CounterBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_CounterUAV;
    std::shared_ptr<ComputeShader> m_ClearCountersCS;  // 子ステップ頭で counter を 0 に
    StagingRing   m_CounterStaging;
    SwarmCounters m_Counters;                // 最後に読めた値（読めなかったフレームは前回の値のまま）
    float    m_PendingPlayerDamage = 0.0f;   // リードバックした分の未消費ぶん
    uint32_t m_LastKillCount = 0;            // 累計 counter の前回値（差分用）
    uint32_t m_LastDamageTotal = 0;
    uint32_t m_LastExpTotal = 0;
    float    m_PendingExp = 0.0f;
    std::unique_ptr<SwarmReadback> m_Readback;   // counter 以外の staging と、読んだ結果の取り出し待ち

    // 誘発の環（ProjEndCS が書く）→ staging 3 枚でリードバック。総数は GPU 上で永久に累積、CPU は読んだ所まで覚える
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_TriggerBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_TriggerUAV;

    // 敵の出来事の環（EnemyAICS・CorpseTrackCS が書く）→ 誘発の環と同じく staging 3 枚でリードバック
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_EnemyEventBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyEventUAV;

    // ダメージの数字の環（SwarmDamageTextCS が書く）→ 同じく staging 3 枚でリードバック
    std::shared_ptr<ComputeShader> m_DamageTextCS;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_EnemyPrevHpBuffer;     // 槽毎に前フレームの hp（死んだ槽は 0。RecycleCS が上書きした槽は新しい hp + 印 SWARM_PREVHP_RECYCLED）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EnemyPrevHpUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_EnemyPrevHpSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_DamagePendingBuffer;   // float4 = 直接 / 毒素 / 経過秒 / 前フレームの毒素
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_DamagePendingUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_DamagePendingSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_DamageTextBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_DamageTextUAV;
    struct DamageTextCB { float step; float merge; uint32_t on; float poisonMerge; };
    static_assert(sizeof(DamageTextCB) == 16, "DamageTextCB: SwarmDamageTextCS の SwarmDamageTextCB と不一致");
    void DispatchDamageText(float dt);   // Flush の砕け散りの後

    // --- Boss の様子（CompactCS が書く 32B → staging 3 枚でリードバック。counter と同じ流儀で待たない）---
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_BossInfoBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_BossInfoUAV;

    // --- 面の固定エリートの様子（SwarmEnemyKindList2CS が書く EliteInfoBlock。中身は SwarmSystemElites.cpp）---
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_EliteInfoBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EliteInfoUAV;
    bool LoadEliteAssets(ID3D11Device* device);
    void ClearEliteInfo();

    // --- プレイヤーが受けた打撃の向き（ContactCS u6 が永久に累積する 48B = Swarm::PlayerHitInfo → staging 3 枚、CPU は差分）---
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_PlayerHitBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_PlayerHitUAV;

    // 生まれた範囲の数の累計。SwarmAreaTrackCS が新しい範囲を見つけた時に足す。
    //   [0] = カメラを揺らす範囲（kAreaShake）、[1 + vfxType] = GPU の VFX レシピ毎（命中の火花・爆発・土煙・毒の池 → 音）
    // 永久に累積・CPU は差分（counters と同じ。SwarmCounters は変えない）
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_AreaBirthBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_AreaBirthUAV;

    // --- 光線の標的（答えの buffer と読み戻し）---
    std::unique_ptr<SwarmBeamTargets> m_BeamTargets;

    // ---- 吸血（中身は SwarmSystemLifesteal.cpp）----
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_LifestealBuffer;   // +0: 吸血の印の敵が失った HP（固定小数、永久に累積）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_LifestealUAV;
    bool CreateLifestealBuffer(ID3D11Device* device);

    // ---- 優先度なしの一番近い敵（中身は SwarmSystemNearestTarget.cpp）----
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_NearestTargetBuffer;   // Swarm::NearestTarget（MoveCS u4 → AimResolveCS u1）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_NearestTargetUAV;
    bool CreateNearestTargetBuffer(ID3D11Device* device);

    // ================================================================
    // 局所の風源（砂旋・渦・CPU の突風）
    // ================================================================
    std::unique_ptr<SwarmWindSources> m_Wind;

    // ================================================================
    // 粒子の発射（弾・範囲・草の火・陽炎・砂・砂旋の砂埃）
    // ================================================================
    // --- 発射予約（RAW UAV。毎フレーム 0 に戻す）---
    // 1スレッドが k 個発射する時、スレッド番号では deadCount と比べられないので
    // 原子的に予約して超過分を諦める。粒子 EmitCS のガードと同じ思想、別の形
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_EmitBudget;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_EmitBudgetUAV;
    std::shared_ptr<ComputeShader> m_EmitCS;           // 弾から粒子を発射
    // 草の火・陽炎・舞う砂・砂旋の砂埃（弾・範囲の後に同じ予約を続けて使う）
    std::unique_ptr<SwarmGroundEmit> m_GroundEmit;

    // ================================================================
    // その他（定数バッファの写し・VFX レシピ表・デバッグ表示・固定ステップ・計測）
    // ================================================================
    // --- 定数バッファ ---
    DirectX::SimpleMath::Vector4 m_CarryColors[32] = {};   // SetCarryColors。SwarmEmitCS の b3、SwarmProjTrailVS の b2
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_FrameCB;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_SpawnCB;
    Swarm::FrameCB m_CachedFrameCB;
    Swarm::AICB m_CachedAICB;
    Swarm::OrbCB m_CachedOrbCB;
    Swarm::KindCB m_CachedKindCB;
    Swarm::BeamCB m_CachedBeamCB = {};   // 光線の起点 / 終点（SetBeam）

    // --- VFX レシピ表（起動時に1回。読み取り専用）---
    SwarmVFXTable m_VFX;

    // --- デバッグ表示（RenderDebug）---
    std::shared_ptr<VertexShader> m_DebugVS;
    std::shared_ptr<PixelShader>  m_DebugPS;
    std::shared_ptr<VertexShader> m_DebugEnemyVS;
    struct DebugCB
    {
        DirectX::SimpleMath::Matrix view;
        DirectX::SimpleMath::Matrix proj;
    };
    static_assert(sizeof(DebugCB) == 128, "DebugCB: SwarmDebugEnemyVS / SwarmDebugProjVS の SwarmDebugCB と不一致");

    uint32_t m_KillAllCount = 0;   // KillAll を呼んだ回数（GetKillAllCount）

    // --- 固定ステップ ---
    float m_Accumulator = 0.0f;
    int   m_LastSubSteps = 0;
    uint32_t m_FrameSeed = 0;

    // --- 計測 ---
    double   m_FlushMs = 0.0;
    uint32_t m_TotalRequested = 0;
    uint32_t m_TotalDispatched = 0;
    uint32_t m_TotalSteps = 0;
};
