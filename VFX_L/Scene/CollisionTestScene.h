// ============================================================
// CollisionTestScene.h
// 衝突 + 物理 + 投射物 + 投射物 VFX / バックパック + プレイヤー
//
// ※杖の内容（spells / areas）はこのシーンが決めるものではない。
//   グリッドの集約結果であり、数値の出どころは Items/*.h に集約されている。
// ※プレイヤーの能力値は PlayerStatsComponent が持つ。
//   シーンはメンバ変数を持たない（roguelite の成長で書き換わるのは
//   常に Entity 側の1ヶ所だけにする）。
// ※デバッグ表示と Graphics まわりだけがシーンの責任。
// ※雑魚は GPU（SwarmSystem）の中にしか居ない。
//
// 出来上がった機能は部品に分けてある（シーンは持って呼ぶだけ）:
//   BattleCamera（カメラ・マウスの捕獲・揺れ）/ RewardCrateSystem（報酬の箱）/
//   FeedbackVFXSystem（レベルアップ・開箱・被弾のエフェクト）/ SceneLighting（太陽・シーン光源）/
//   MobSpawner（雑魚の湧き）/ StressTestTools（負荷テスト）
// ImGui のパネル・デバッグ描画・TEMP-TEST の自動テストは CollisionTestSceneDebug.cpp
// ============================================================
#pragma once
#include "Scene/SceneBase.h"
#include "Camera/BattleCamera.h"
#include "ECS/Registry.h"
#include "ECS/Entity.h"

#include "Collider/CollisionSystem.h"
#include "ECS/System/PhysicsSystem.h"
#include "Player/PlayerControlSystem.h"
#include "Player/PlayerStateSystem.h"
#include "Player/PlayerAnimSystem.h"
#include "Player/LifestealHeal.h"
#include "ECS/System/SkinnedAnimSystem.h"
#include "ECS/System/ClothChainSystem.h"
#include "ECS/System/WeaponSystem.h"
#include "Swarm/AreaVFXPlayer.h"
#include "ECS/System/MeshVFXSystem.h"
#include "ECS/System/BackpackAggregateSystem.h"
#include "UI/LevelUpSystem.h"
#include "ECS/System/RenderSystem.h"
#include "Graphics/Renderer/StaticPropRenderer.h"
#include "Graphics/Renderer/GrassRenderer.h"
#include "World/GrassFireField.h"
#include "World/SandField.h"
#include "World/SandFootprints.h"
#include "World/MiasmaField.h"
#include "World/WindGrid.h"
#include "World/GroundDebris.h"
#include "World/WindTrees.h"
#include "World/WaterSurface.h"
#include "World/Tumbleweeds.h"
#include "World/DandelionField.h"
#include "World/GrassShreds.h"
#include "ECS/System/InteractionSystem.h"
#include "ECS/System/RewardCrateSystem.h"
#include "ECS/System/PickupSystem.h"
#include "ECS/System/FeedbackVFXSystem.h"
#include "ECS/System/PlayerVFXSystem.h"
#include "ECS/System/SpellFxSystem.h"
#include "World/WeatherSystem.h"
#include "Audio/BattleAudio.h"
#include "Particle/GPUParticleSystem.h"
#include "VFX_Editor/VFXEffect.h"
#include "VFX_Editor/VFXSpriteRenderer.h"
#include "VFX_Editor/VFXBeamRenderer.h"
#include "VFX_Editor/VFXMeshRenderer.h"
#include "VFX_Editor/VFXLiquidRenderer.h"
#include "ECS/System/ManaSystem.h"
#include "Enemy/Spawn/MobSpawner.h"
#include "Enemy/Spawn/StageDirector.h"
#include "Enemy/Boss/BossAttacks.h"
#include "Enemy/Boss/BossIntro.h"
#include "Enemy/Elite/EliteAttacks.h"
#include "Enemy/SandTornadoFx.h"
#include "Graphics/Light/SceneLighting.h"
#include "Graphics/Light/CloudShadows.h"
#include "Graphics/PostProcess/Outline.h"
#include "Graphics/PostProcess/AmbientOcclusion.h"
#include "Graphics/Light/ShadowMap.h"
#include "Debug/StressTestTools.h"
#include "Debug/SpellLab.h"
#include "Debug/FlowDebugView.h"
                
#include "World/GridWorld.h"
#include "World/TerrainGenerator.h"
#include "World/MapData.h"
#include "World/StageConfig.h"
#include "Swarm/SwarmWarnCircle.h"

#include "UI/GameUI.h"
#include "UI/TutorialGuide.h"
#include "UI/TitleScreenUI.h"
#include "UI/StageSelectUI.h"
#include "Core/GameProgress.h"
#include "Graphics/PostProcess/SceneSnapshot.h"
#include "Camera/CameraBase.h"
#include "SpellID.h"      // ItemID
#include <memory>
#include <vector>

class BattleAutoTest;   // TEMP-TEST: 自動テスト（Debug/AutoTest/）
class SwarmSystem;

class CollisionTestScene : public SceneBase
{
public:
    CollisionTestScene();
    ~CollisionTestScene() override;   // SwarmSystem の中身が見える .cpp で消す

    void Init()     override;
    void Shutdown() override;
    void Update(float dt) override;
    void Render(Renderer& renderer) override;

protected:
    // 魔法の実験場（SpellLabScene が立てる。Init で平地・湧きなし・無敵などに分岐する）
    bool m_LabScene = false;
    // タイトル画面（TitleScene が立てる）：草原の地形・草・空はそのまま、敵・箱・門・HUD なし。
    // 丘の上に立つプレイヤーをカメラがゆっくり回り、手前に TitleScreenUI。中身は CollisionTestSceneTitle.cpp
    bool m_TitleScene = false;
    // ステージ選択（StageSelectScene が立てる）：タイトルと同じ作り（選んだマップの景色をカメラが回る）で手前に StageSelectUI。
    // 中身は CollisionTestSceneSelect.cpp
    bool m_SelectScene = false;
    bool IsMenuScene() const { return m_TitleScene || m_SelectScene; }   // 敵・箱・門・HUD・自動テストを回さない画面

private:
    // ---- タイトル画面（CollisionTestSceneTitle.cpp）----
    void InitTitle();               // Init の終わり：プレイヤーを丘の上へ、夕方の光、カメラ、メニュー
    void UpdateTitle(float dt);     // Update の代わり（操作・湧き・武器は回さない）
    void UpdateTitleCamera(float dt);          // CollisionTestSceneTitleCamera.cpp
    void UpdateTitleCameraInput(float dt);     // 右ドラッグで回す・ホイールで寄る（タイトルだけ）
    float TitleCamYawDeg() const;              // プレイヤーから見たカメラの方角（度）
    void PlaceTitleStand();        // 立つ所とカメラの向きを選んでプレイヤーを置く（m_TitleFocus / m_TitleFacing。選択画面と共用）
    void ApplyTitleLight(const SceneLighting::Preset& base);   // 午後遅くの光（太陽はカメラの側の斜めから）
    void UpdateTitleWorld(float dt, bool demo);   // 景色の更新（物理・アニメ・草・GPU・粒子）。demo = 戦いの見本をスローで回す

    // ---- ステージ選択（CollisionTestSceneSelect.cpp）----
    void InitSelect();
    void UpdateSelect(float dt);
    void ApplySelectLight();        // 草原はタイトルの午後の光、他はそのマップの照明
    StageSelectUI m_SelectUI;
    std::string m_RebuildProfile;        // TEMP-TEST：RebuildTerrain の各段の ms（コンソールと select 自動テストの記録用）
    // 3 つのマップの地形を最初に全部建てておき、切替は「出す / しまう」だけ（切替で建て直さない）。
    // しまう = その地形の実体から ModelComponent / ColliderComponent を外して預かる（描かれず・当たらず）、出す = 戻す。
    // 中身は CollisionTestSceneSelect.cpp（SelectWorlds）
    struct SelectWorlds;
    std::shared_ptr<SelectWorlds> m_SelectWorlds;
    void BuildSelectWorlds();            // Init で建った地形を 1 つ目として預かり、残りの 2 つも建てて預かる
    void ActivateSelectWorld(int map);   // そのマップを出して、格子・置物・草・GPU の表・立つ所・光を差し替える
    std::vector<uint8_t> m_GrassMask;    // 今の地形の草の生える所（BuildTerrain が記録。地形の出し入れで草を建て直す）

    // ---- プレイの計画（ステージ選択で決まる）：m_StageIndex のマップを m_RunTier 面続ける、今は m_RunPos 面目 ----
    int   m_RunPos = 1;             // 何面目か（1 始まり）。難度（StageConfig::PosDifficulty）と商店の値段はこれで決まる
    int   m_RunTier = 1;
    float m_ExpMul = 1.0f;          // Tier の経験値倍率（GPU から受け取った経験値に掛ける）
    bool  HasNextStage() const { return m_RunPos < m_RunTier; }
    // 戦いの見本：
    // 見栄えのする魔法をバックパックに並べ、画面の奥から雑魚・自爆兵を寄せ続け、プレイヤーが自動で撃って吹き飛ばす
    void InitTitleDemo();
    void UpdateTitleDemo(float dt);
    void SpawnTitleEnemies(int count, float minDist, float maxDist);
    float m_TitleSpawnTimer = 0.0f;
    float m_TitleMeteorTimer = 0.0f;
    // ---- タイトルの場面の巡回（CollisionTestSceneTitleShow.cpp）----
    // 草原・黄昏 → 砂漠・砂嵐 → 遺跡・夜 を kTitleVignetteTime 秒ずつ回す（地形は選択画面と同じく 3 つとも建てて出し入れ）。
    // 場面毎に光・天候・背嚢の魔法・敵を整える。マウスの動き（パッドはメニューを動かした時）で地面に風を起こす
    void InitTitleShow();                    // 3 つの地形を建てて最初の場面を始める
    void UpdateTitleShow(float dt);          // 場面の時間・暗転・切替（実時間）
    void StartTitleVignette(int index);      // その場面の地形・光・天候・魔法・敵
    void UpdateTitleCursorWind(float dt);    // マウスの下の地面へ風（実時間）
    void UpdateTitleTornadoes(float dt);     // 砂嵐の術師の詠唱から砂旋を出し、柱を動かす（戦いの時間）
    void BuildTitleBackpack(const ItemID* spells, int spellCount, const ItemID* runes, const int* runeTargets, int runeCount);
    struct TitleShowState
    {
        int   index = 0;
        float time = 0.0f;
        bool  switched = false;   // 一度でも場面を替えた（明るくなる時の暗転を出す）
        bool  userEdited = false; // 右下の表で魔法を組み替えた（以後の場面も組んだ魔法のまま）
        bool  hasCursor = false;
        DirectX::SimpleMath::Vector3 cursorGround;
        DirectX::SimpleMath::Vector3 cursorVel;   // m/s（ならした値）
        int   lastMenu = -1;
        std::vector<DirectX::SimpleMath::Vector3> ignites;   // 1 フレームに 1 つずつ火を付ける所
    };
    TitleShowState m_TitleShow;
    TitleScreenUI m_TitleUI;
    CameraBase    m_TitleCam;
    DirectX::SimpleMath::Vector3 m_TitleFocus;   // プレイヤーの足元（カメラが回る中心）
    float         m_TitleFacing = 0.0f;          // カメラの振れの真ん中（プレイヤーから見たカメラの方角、度）。敵はこの反対（画面の奥）から来る
    float         m_TitleTime = 0.0f;
    // マウスでの操作。放して少し経つと自動の回転へ戻る
    struct TitleCamControl
    {
        float yawDeg = 0.0f;     // 自動の回転に足す角度
        float height = 1.0f;     // カメラの高さの倍率
        float zoom = 1.0f;       // 距離の倍率（高さにも掛ける）
        float idle = 1.0e3f;     // 最後に触ってからの秒
        bool  dragging = false;
    };
    TitleCamControl m_TitleCamCtl;
    static constexpr float kTitleCamDistance = 10.0f;   // プレイヤーからカメラまで（水平、m）
    static constexpr float kTitleCamHeight = 5.8f;      // 足元からのカメラの高さ。見下ろす：目の高さだと外周の碗の斜面がどの向きにも背景を塞ぐ
    static constexpr uint32_t kTitleSeed = 12345;   // タイトルの地形はいつも同じ（見え方を決めて置ける）

    // ---- リザルトの背景の写真（Graphics/PostProcess/SceneSnapshot）----
    // 爆発の山場（HighlightPicker）か、それが無ければ力尽きた / クリアの瞬間を、UI を描く前に写す
    HighlightPicker m_Highlight;
    bool  m_SnapshotThisFrame = false;   // このフレームの Render で写す
    bool  m_SnapshotIsHighlight = false;
    bool  m_EndShotChecked = false;      // 終わった瞬間の写真（山場が無かった時）を決めた
    float m_GoldAtStart = 0.0f;          // 面の始めの WalletComponent::earned（この面で拾った金貨 = 差）
    void  OnExplosions(int count);       // 揺れ（カメラ）と山場の数え（写真）を一緒に

    // ---- Init の各段（CollisionTestSceneInit.cpp。Init が上から順に呼ぶ）----
    void InitRenderers(ID3D11Device* device, ID3D11DeviceContext* context);   // 粒子・VFX の描画・UI・アウトライン・影
    void InitStage();                                                         // 何面目か・Tier・面の照明
    void InitTerrainWorld(const StageDef& stageDef, ID3D11Device* device, ID3D11DeviceContext* context);
    void InitSwarm(const StageDef& stageDef, ID3D11Device* device, ID3D11DeviceContext* context);
    void InitPlayer(const StageDef& stageDef, ID3D11Device* device);
    void InitStageFlow(const StageDef& stageDef, ID3D11Device* device);

    // ---- フレーム処理（Update / HUD の目印 / EndRun = CollisionTestSceneUpdate.cpp、UpdateGameplay = ...Gameplay.cpp、
    //      風・箱・門・マスの塞ぎ = ...Field.cpp、問い合わせ = CollisionTestScene.cpp）----
    void UpdateScreenSize();
    void UpdateGameplay(float dt);
    float TrackPlayerHpLoss();       // このフレームに減った HP（最初のフレームは 0）
    void UpdateHudMarkers();         // 画面外の目印（報酬の箱 = 黄、エリート = 赤）
    void UpdateBossAttacks(float dt, const DirectX::SimpleMath::Vector3& player);   // Boss の技：輪・衝撃波・突進・当たり（CollisionTestSceneBoss.cpp）
    void StartPlayerIntro();                                    // 面の始めのプレイヤーの登場（CollisionTestScenePlayerIntro.cpp）
    void UpdatePlayerIntro(float dt);
    void EndPlayerIntro();
    void ApplyIceFloor();                                       // 凍った池の上に立たせる（CollisionTestSceneField.cpp）
    void ApplyGrassCover();                                     // 草の覆いの図を地面の材質へ（草を建て直した後。CollisionTestSceneField.cpp）
    void StartPlayerDeath();                                    // プレイヤーの死の演出（CollisionTestScenePlayerDeath.cpp）
    void UpdatePlayerDeath(float dt);
    void PushEnemiesAway(float radius);
    BossIntro::Frame UpdateBossIntro(float dt);                 // 門から呼んだ Boss の登場の演出（CollisionTestSceneBossIntro.cpp）
    void ApplyBossIntroSteer(const BossIntro::Frame& f);        // 演出の間の Boss の歩き / 殴らないを GPU へ（BossAttacks の指示の上書き）
    // Boss の狂暴の咆哮・倒した瞬間の演出（CollisionTestSceneBossDrama.cpp）
    void UpdateBossDrama(float dt, const BossAttacks::Input& in, const BossAttacks::Output& out);
    // Boss 毎の技の合図：音・見た目・騎士の鎖と復活（CollisionTestSceneBossSignals.cpp）
    void UpdateBossMoveSignals(const BossAttacks::Input& in, const BossAttacks::Output& out, const Vector3& player);
    bool IsPlayerDead();
    const Vector3* PlayerPos();      // プレイヤーの位置（居なければ null）。部品へ渡す用
    void PushWind();                 // 世界の風（WeatherSystem::Wind）を草・マント・粒子・草の火へ渡す（毎フレーム、粒子の Flush の前）
    // 突風を風源にする：プレイヤーの前に渦 + 風下へ押す風（SwarmSystem::Wind().AddBurst）。流線の粒子・草・落ち葉・煙が巻かれる
    // self = プレイヤー自身の突風（マントは受けない）。石の守護獣の翼の突風などは false
    void AddGustWindBurst(const DirectX::SimpleMath::Vector3& pos, const DirectX::SimpleMath::Vector2& dir, float length, float radius, bool self = false);
    void RespawnCrates();            // 報酬の箱をプレイヤーの周りへ並べ直す（開始時・地形の作り直し・パネル）
    void EndRun();                   // 戦績を書いてリザルトへ

    // ---- ImGui / デバッグ描画（CollisionTestSceneDebug.cpp）----
    void DrawDebugUI();
    void DrawPlayerPanel();
    void DrawWandPanel();
    void DrawSwarmPanel();
    void DrawItemDatabasePanel();
    void DrawTerrainPanel();
    void DrawEnemiesPanel();
    void DrawBloomPanel();   // 後処理 bloom の調整（Graphics 側の BloomParams を直接触る）
    void DrawGameplayDebug();   // 衝突体のワイヤ・杖・格子（UpdateGameplay の最後）
    void DrawColliderDebug(Entity e, const Color& color);
    void DrawWandDebug();
    void RebuildPlayerMesh();

    // ---- TEMP-TEST: VFXL_BATTLE_AUTOTEST=<名前>（自動テスト）----
    // 自動テストの中身は Debug/AutoTest/ に 1 本 1 ファイル（BattleAutoTest を継ぐ）。シーンは名前で 1 つ作って回すだけ。
    // 出来事は実時間（ms）付きで autotest.log へ（画面の連写と突き合わせる）
    friend class BattleAutoTest;
    bool  m_AutoTest = false;
    int   m_AutoStep = 0;
    float m_AutoTime = 0.0f;
    bool  m_AutoInteract = false;   // true = このフレームに F を押した扱い
    std::shared_ptr<BattleAutoTest> m_AutoRunner;
    void  AutoTestLog(const char* what);
    void  UpdateAutoTest(float dt);   // gameplay の最後から

private:
    BattleCamera m_Camera;   // FollowCamera は m_Camera.Camera()
    Registry     m_Registry;
    float        m_PrevPlayerHp = -1.0f;   // -1 = まだ読んでいない（最初のフレームで揺らさない）
    LifestealHeal m_Lifesteal;             // 吸血のルーン：GPU の吸血の累計 → HP
    float m_BatHealTotal = 0.0f;           // 吸血コウモリが戻した HP の累計（自動テスト用）
    bool         m_PrevDebugGrid = true;   // 入る前の DebugManager の参照格子（Shutdown で戻す）
    uint32_t     m_PortalVfx = 0;          // Boss の門の渦（AreaVFXPlayer のインスタンス。0 = 無し）

    // 置物（Boss の門の柱）の下で雑魚用に塞いだマス。元は歩けたマスだけ覚え、
    // 柱が消えたら戻す（報酬の箱は衝突が無いので塞がない）
    struct PropBlock { Entity entity; std::vector<int> cells; };   // Boss の門の柱
    std::vector<PropBlock> m_PropBlocks;
    void BlockPropCells();     // RespawnCrates の最後（前の分は戻してから塞ぎ直す）
    void UpdatePropBlocks();   // 毎フレーム：消えた柱の分を戻す
    void BlockUnreachablePockets();   // 地形の直後：フィールドの真ん中へ歩いて行けないマスを塞ぐ
    void BuildClimbMap();             // 雑魚が登れる障害物（World/ClimbMap）。地形を GPU へ上げる直前に

    // ============================================================
    // Systems
    // 実行順は UpdateGameplay の並びがすべて。
    // 宣言順には意味を持たせない。
    // ============================================================
    CollisionSystem         m_CollisionSystem;
    PhysicsSystem           m_PhysicsSystem;
    PlayerControlSystem     m_PlayerControlSystem;
    PlayerStateSystem       m_PlayerStateSystem;
    PlayerAnimSystem        m_PlayerAnimSystem;    // ステートマシン → クリップ名
    SkinnedAnimSystem       m_SkinnedAnimSystem;   // クリップの時計
    ClothChainSystem        m_ClothChainSystem;    // マントの揺れ
    WeaponSystem            m_WeaponSystem;
    ManaSystem              m_ManaSystem;
    AreaVFXPlayer           m_AreaVFX;             // CPU から出した範囲攻撃・反応のエフェクトの見た目
    int                     m_AreaTestProfile = 1; // Swarm パネルの Area Test 用
    MeshVFXSystem           m_MeshVFXSystem;       // モデル表面からの粒子（燃焼消滅など）
    LevelUpSystem           m_LevelUpSystem;
    InteractionSystem       m_Interaction;         // 近づいて F で使う物（報酬の箱）
    std::wstring            m_PromptBuf;           // 報酬の箱の案内（値段入り。GameUI はポインタを持つので文字列はここに置く）
    wchar_t                 m_ObjectiveBuf[96] = {};   // HUD の目標の一行（同上）
    BackpackAggregateSystem m_BackpackAggregate;
    RenderSystem            m_RenderSystem;
    StaticPropRenderer      m_StaticProps;   // 野原の置物（ModelComponent::batched）をまとめて描く
    GrassRenderer           m_Grass;         // 野原の草（GPU で生やす葉。風・踏み跡）
    GrassFireField          m_GrassFire;     // 草の延焼（温度・燃料のテクスチャ。爆発・火球が熱源）
    SandField               m_Sand;          // 砂漠の砂の面（濡れ・熱・陽炎・凹み。CollisionTestSceneSand.cpp）
    SandFootprints          m_Footprints;    // 砂漠のプレイヤーの足跡（CollisionTestSceneSand.cpp）
    MiasmaField             m_Miasma;        // 遺跡の瘴気（3D の濃さの箱。風で散る・巻き上がる・火で晴れる。CollisionTestSceneMiasma.cpp）
    WindGrid                m_WindGrid;      // プレイヤーに付いて動く風の格子
    GroundDebris            m_Debris;        // 地面の落ち葉・草屑・小枝（突風・爆発・強風で舞う）
    WindTrees               m_WindTrees;     // 風で揺れる木・茂み（草原。モデルの木の代わりにプロシージャルに作る）
    WaterSurface            m_Water;         // 水たまりの水面（風・足・雨・爆発の時だけ動く）
    Tumbleweeds             m_Tumbleweeds;   // 転がり草（砂漠・遺跡。風・竜巻・渦・突風に転がされ巻き上げられる）
    DandelionField          m_Dandelions;    // タンポポの綿毛（草原。風源・強い風・踏み跡でほどけて飛ぶ）
    GrassShreds             m_GrassShreds;   // 風源が草地から巻き上げる草屑
    void BuildWindToys();            // 地形を建てた / 出し入れした後：転がり草とタンポポを置き直す（CollisionTestSceneTerrain.cpp）
    void UpdateWindToys(float dt);   // 毎フレーム（止まっている間は呼ばない）：転がり草を動かし、タンポポの時計を進める

    // ---- 部品 ----
    RewardCrateSystem       m_Crates;              // 報酬の箱
    TutorialGuide           m_Tutorial;            // 初回のチュートリアル（HUD の案内と目標の行に出す）
    PickupSystem            m_Pickups;             // 場の拾い物（磁石）
    FeedbackVFXSystem       m_Feedback;            // レベルアップ・開箱・被弾のエフェクト
    PlayerVFXSystem         m_PlayerVFX;           // プレイヤーの動きのエフェクト（詠唱の光・土煙・着地・尾・被弾の閃き）
    SpellFxSystem           m_SpellFx;             // 魔法の CPU 側の見た目（アイススパイクの氷のトゲ）
    WeatherSystem           m_Weather;             // 時刻（昼 → 夜）と天候の出来事（雨・砂嵐・雷）。照明を毎フレーム上書き
    BattleAudio             m_Audio;               // 戦闘の音（GPU の範囲・プレイヤーの動き・BGM）
    SceneLighting           m_Lighting;            // 太陽・環境光・シーン光源
    CloudShadows            m_Clouds;              // 地面を流れる雲の影
    Outline                 m_Outline;             // トゥーンのアウトライン（不透明な物の後、草の前）
    AmbientOcclusion        m_AmbientOcclusion;    // SSAO（アウトラインの後に作り、次のフレームの陰影が明暗の境を押すのに読む）
    ShadowMap               m_Shadows;             // 太陽の影（3 段のカスケード）
    MobSpawner              m_Mobs;                // 雑魚の湧き（GPU へ依頼）
    StageDirector           m_Stage;               // 1 面の進行（制限時間・エリートの時間表）
    BossAttacks             m_BossAttacks;         // Boss の技
    bool                    m_DeathFxStarted = false;    // プレイヤーの死の演出を始めた
    Vector3                 m_DeathFeet = Vector3::Zero; // 倒れた所の足元
    uint32_t                m_DeathMotesFx = 0;          // 体から立ち上る光の粒のインスタンス
    float                   m_DeathCamDistance = 0.0f;   // 寄せ始めのカメラ
    float                   m_DeathCamPitch = 0.0f;
    float                   m_DeathCamYaw = 0.0f;
    float                   m_DeathCamHeight = 0.0f;
    float                   m_PlayerIntroT = -1.0f;      // プレイヤーの登場の経過秒（負 = していない。CollisionTestScenePlayerIntro.cpp）
    bool                    m_PlayerIntroShown = false;  // もう現れた
    bool                    m_PlayerIntroLog = false;    // TEMP-TEST: 撮影の行を書く（VFXL_PLAYER_INTRO）
    float                   m_IntroCamDistance = 0.0f;   // 演出の後に戻すカメラ
    float                   m_IntroCamPitch = 0.0f;
    float                   m_IntroCamYaw = 0.0f;
    Vector3                 m_IntroFeet = Vector3::Zero; // 足元（魔法陣・光の柱の位置）
    uint32_t                m_IntroPillarFx = 0;         // 光の柱のインスタンス
    BossIntro               m_BossIntro;           // 門から呼んだ Boss の登場
    uint32_t                m_BossIntroVfx = 0;    // その間の赤く荒れた門の渦
    // ---- Boss の狂暴・撃破の演出（CollisionTestSceneBossDrama.cpp）----
    uint32_t                m_BossRageVfx = 0;     // 狂暴の間 Boss に付く赤い火の粉（ループ。0 = 出ていない）
    bool                    m_BossDefeatSeen = false;   // 倒した演出を出した（IsBossDefeated の立ち上がり。次の Boss が湧いたら戻す）
    float                   m_DefeatSlowLeft = 0.0f;    // 倒した瞬間のスローの残り（実時間の秒。Update が gameplay の dt を縮める）
    float                   m_DefeatSlowMul = 1.0f;     // その間のゲームの速さ（BossDrama が入れる）
    float                   m_DefeatWaveR = -1.0f;      // 倒した所から広がって雑魚を砕く波の今の半径（< 0 = 無し）
    float                   m_DefeatWaveNext = 0.0f;    // 次に範囲を置くまで（gameplay の秒）
    Vector3                 m_DefeatPos;                // 倒した所（地面の高さ）
    wchar_t                 m_BossDramaText[64] = {};   // 「〇〇が怒り狂った！」「〇〇を倒した！」（案内は文字列を写さないのでここに持つ）
    uint32_t                m_BossSlamHits = 0;    // 自動テストの記録用：スラムがプレイヤーに当たった数
    // ---- 砂の守護者の技の見た目（CollisionTestSceneBoss.cpp）----
    IceSpikeField           m_SandSpikes;          // 「砂の槍」の石のトゲ（IceSpikeField を石の地刺のモデルで）
    uint32_t                m_BossMoundVfx = 0;    // 潜砂の砂丘（Boss に付いて動く。0 = 出ていない）
    uint32_t                m_BossAuraVfx = 0;     // 砂の守護者の体の周りに舞う砂（地上に居る間ずっと。0 = 出ていない）
    uint32_t                m_PlayerVenomVfx = 0;  // 大サソリの毒に掛かっている間、プレイヤーに付く緑の泡（0 = 出ていない）
    SandTornadoFx           m_SandTornadoes;       // 砂嵐の術師の砂旋の本体（CPU が同じ直線で追う砂色の柱）
    uint32_t                m_SandTornadoKillSerial = 0;   // KillAll の回数（変わったら柱を全部消す）
    struct BossDelayedVfx { float wait = 0.0f; int id = 0; DirectX::SimpleMath::Vector3 pos; };
    std::vector<BossDelayedVfx> m_BossDelayedVfx;  // 砂の槍の根元の砂煙（トゲの前線が通る時刻に出す）
    // 面の Boss に合わせる（技の組み合わせ・石のトゲの見た目）。ignoreEnv = トレーニングのメニューで選んだ時（VFXL_BOSS_TYPE より優先）
    void InitBossFx(BossType type, bool ignoreEnv = false);
    void UpdateBossSandFx(float dt, const BossAttacks::Input& in, const BossAttacks::Output& out);   // 流沙の効き・風源・砂丘・槍のトゲ・砂煙
    // ---- 砂嵐の魔神の見た目（CollisionTestSceneBossDjinn.cpp）----
    uint32_t                m_DjinnVortexVfx = 0;  // 下半身の砂旋（浮いている間ずっと。0 = 出ていない）
    bool                    m_DjinnVortexPhase2 = false;   // 今の下半身の砂旋は二段目の（降りた後の広い）方か
    uint32_t                m_DjinnBreathVfx = 0;  // 炎の息（吐いている間。0 = 出ていない）
    float                   m_DjinnBreathYawDeg = 0.0f;   // その見た目を今向けている向き（度。RotateInstance は差分）
    uint32_t                m_DjinnShiftVfx = 0;   // 砂渡りで地面の下を走る間の砂の流れ
    struct DjinnDevilFx { uint32_t id = 0; uint32_t vfx = 0; };
    std::vector<DjinnDevilFx> m_DjinnDevilFx;      // 砂嵐召喚の砂旋の見た目（BossAttacks::Devils() の id と対応）
    void UpdateBossDjinnFx(float dt, const BossAttacks::Input& in, const BossAttacks::Output& out);   // 下半身の砂旋・砂旋の柱と風源・息・砂渡り・拳
    void ClearBossDjinnFx();
    // ---- 骸の王の見た目と足元の効き（CollisionTestSceneBossKing.cpp）----
    uint32_t                m_KingMistVfx = 0;     // 足元の闇の水溜まり（Boss が居る間ずっと）
    std::vector<DjinnDevilFx> m_KingOrbFx;         // 呪いの玉の見た目（BossAttacks::KingOrbs() の id と対応）
    uint32_t                m_KingRaised = 0;      // 大起尸で起こした骸骨の数（累計。自動テスト用）
    void UpdateBossKingFx(float dt, const BossAttacks::Input& in, const BossAttacks::Output& out);
    void ClearBossKingFx();
    // ---- 石の守護獣の見た目とプレイヤーの石化（CollisionTestSceneBossBeast.cpp）----
    uint32_t                m_BeastDustVfx = 0;    // 飛んでいる間、羽ばたきが足元に巻き上げる土埃（0 = 出ていない）
    uint32_t                m_BeastBreathVfx = 0;  // 石化の息（吐いている間）
    float                   m_BeastBreathYawDeg = 0.0f;
    uint32_t                m_BeastDiveVfx = 0;    // 急降下で滑空している間の砂煙
    uint32_t                m_PlayerPetrifyVfx = 0;// 石化が溜まっている間、プレイヤーに付く灰色の石の欠片と埃
    float                   m_PlayerStoneLook = 0.0f;// 石化の灰色（0..1、1 = 石化しきり = アニメとマントも止める。毎フレーム Boss の技が書く）
    uint32_t                m_BeastPetrified = 0;  // 石になった回数（累計。自動テスト用）
    float                   m_BeastPrevWing = 0.0f;// 前のフレームの翼の角度（打ち下ろした瞬間に足元の草を倒す）
    std::vector<DjinnDevilFx> m_BeastShardFx;      // 石羽の散弾の羽根の見た目（BossAttacks::BeastShards() の id と対応）
    void UpdateBossBeastFx(float dt, const BossAttacks::Input& in, const BossAttacks::Output& out);
    void ClearBossBeastFx();

    // ---- 遺跡の敵（CollisionTestSceneRuins.cpp）----
    // 鎖の番人の投げた鎖：鉤が向きの先へ飛び（当たり = 鉤の線とプレイヤーの横の距離）、当たればプレイヤーを番人の前へ引き寄せ、戻る。
    // 見た目は ECS のモデル（鎖の区切り + 鉤、卡通・赤い縁取り付き）を毎フレーム並べ直す
    struct ChainHook
    {
        DirectX::SimpleMath::Vector3 origin;   // 根元（番人の手の高さ）
        DirectX::SimpleMath::Vector3 dir;      // 水平の向き（単位）
        float out = 0.0f;                      // 根元から鉤までの長さ（m）
        float reach = 12.0f;                   // 届く長さ（KindCB::wardenRange）
        int   state = 0;                       // 0 = 飛ぶ、1 = 引っ掛けて引く、2 = 戻る
        float timer = 0.0f;
        // 墓守の騎士の双鎖：根元の前 pullStop まで引く、damage ≥ 0 ならその値（< 0 = 番人の接触 × wardenDamageMul）、
        // boss = 掛かったら BossAttacks::OnChainCaught（すぐ重撃）
        float pullStop = 1.6f;
        float damage = -1.0f;
        bool  boss = false;
        float hitRadius = 0.55f;               // 鉤の当たりの太さ（+ プレイヤーの半径）。双鎖は BossAttacks::chainWidth の半分
    };
    std::vector<ChainHook> m_Chains;
    std::vector<Entity> m_ChainSegEntities;    // 鎖の区切りの実体（使い回し。使わない物は見えなくする）
    std::vector<Entity> m_ChainHookEntities;
    std::shared_ptr<Model> m_ChainSegModel, m_ChainHookModel;
    uint32_t m_ChainHits = 0;                  // 自動テスト用（累計）
    uint32_t m_ShatterCount = 0;               // 砕氷（凍った敵を氷の範囲が砕いた）の累計。自動テスト用
    void UpdateRuinsFoes(float dt, const DirectX::SimpleMath::Vector3& player);   // 出来事の見た目・鎖
    void LayoutChains();                       // 鎖の実体を並べる
    void ClearRuinsFoes();                     // 鎖の実体を消す（Shutdown・場を消す時）
    // ---- 面の固定エリート（CollisionTestSceneElites.cpp）----
    EliteAttacks m_StageElites;
    std::vector<Swarm::WarnCircle> m_WarnCircles;      // Boss とエリートの地面の予告（まとめて SetWarnCircles）
    std::vector<std::pair<Entity, uint32_t>> m_EliteChestFx;   // 金色の宝箱と光の粒のエフェクト
    uint32_t m_EliteHits = 0;                                  // 自動テスト用（技が当たった累計）
    void InitElites();                                         // 面の個体・皮と飾り（InitBossFx から）
    void UpdateElites(float dt, const DirectX::SimpleMath::Vector3& player);   // 技・当たり・宝箱・HUD の条
    StressTestTools         m_Stress;              // 負荷テスト・Mesh 発射の確認
    SpellLab                m_SpellLab;            // 魔法を自由に組み合わせて試す実験場

    // --- GPU 側 gameplay（雑魚・投射物・オーブ）---
    std::unique_ptr<SwarmSystem> m_Swarm;   // GPU の群れ（雑魚・弾・範囲・オーブ）。コンストラクタで作る

    // --- Particle / VFX / Billboard ---
    GPUParticleSystem           m_ParticleSystem;
    VFXContext                  m_VFXContext;
    VFXSpriteRenderer           m_SpriteRenderer;   // Sprite entry（連番画像）。レベルアップ・開箱などの CPU エフェクト
    VFXBeamRenderer             m_BeamRenderer;     // Beam entry（光線）
    VFXMeshRenderer             m_MeshRenderer;     // Mesh entry（水晶玉の光球の球など）
    VFXLiquidRenderer           m_LiquidRenderer;   // Liquid entry（CPU で出す液溜まり。GPU の範囲の物は m_Swarm が描く）
    std::shared_ptr<Texture>    m_ParticleTexture;
    float m_TotalTime = 0.0f;
    float m_RunTime = 0.0f;       // 遊んでいる時間（止まっている間・死んだ後は進まない）。HUD とリザルト用

    // --- 戦績（死亡時に RunResult へ写してリザルトへ渡す）---
    static constexpr float kDeathToResult = 3.0f;   // 死亡からリザルトまでの秒数（「力尽きた」の幕を 2 秒ほど見せる）
    float m_ExpGained = 0.0f;     // 拾った経験値の合計
    float m_DeathTimer = 0.0f;    // 死亡してからの秒数
    bool  m_RunEnded = false;     // リザルトへの切替を依頼済み

    GameUI m_GameUI;
    GridWorld m_Grid;

    // --- 画面サイズ（Graphics から毎フレーム取る）---
    float m_ScreenW = 1920.0f;
    float m_ScreenH = 1080.0f;

    // --- Entities ---
    Entity m_Player = 0;
    std::vector<Entity> m_Terrain;

    // --- 表示切替 ---
    // デバッグの線（衝突体・杖・格子）は既定で切（重いので。パネルの Game Test から入れる）
    bool m_ShowWireframe = false;
    bool m_ShowMesh = true;
    bool m_ShowWandDebug = false;
    bool m_ShowGridDebug = false;   // プレイヤーの周りの格子（通行・流れ場）
    FlowDebugView m_FlowDebug;      // F8：風・経路の流れ場・群れの動きをミニマップのような窓で
    bool m_ShowSwarmDebug = false;

    // ※粒子だけを個別に消せるようにしておく。
    //   負荷の出どころが粒子かどうかを切り分けるため。
    bool m_ShowParticle = true;

    // ============================================================
    // プレイヤー調整用（シーン側に残す値）
    //
    // moveSpeed / jumpPower / radius / height は
    // PlayerStatsComponent が持つのでここには置かない。
    // 両方に置くと「移動速度 +10%」の書き先が2ヶ所になる。
    //
    // ここに残すもの:
    //   color    = 見た目だけの値（能力値ではない）
    //   gravity  = シーンの環境値（プレイヤーの能力ではない）
    //   spawnPos = テスト用の復帰位置
    // ============================================================
    float m_PlayerColor[3] = { 0.3f, 0.6f, 1.0f };
    float m_Gravity = -25.0f;
    float m_SpawnPos[3] = { 0.0f, 5.0f, 0.0f };

    // --- 地形 ---
    // 地形の設定。seed は開始時ごとに乱数（環境変数 VFXL_TERRAIN_SEED があればその値。再現用）。
    // Terrain パネルから変えて Regenerate
    TerrainGenerator::Config m_TerrainConfig;
    // 三層（山頂・洞窟）のマス。箱を山頂・洞窟にも置き、Boss の門を洞窟の奥に置く
    TerrainGenerator::Layout m_TerrainLayout;

    // --- 地図のデータ（World/MapData）---
    // 生成でも読み込みでも、建てた物の記録を持つ（保存・エディタの元）。中身は CollisionTestSceneTerrain.cpp
    MapData::Map m_TerrainMap;
    std::string  m_MapFile;              // 読む地図の名前（空 = seed から生成）。StageDef::mapFile / VFXL_MAP / Terrain パネル
    bool         m_MapLoaded = false;    // 今の地形はファイルから建てた
    char         m_MapNameBuf[64] = "map01";   // Terrain パネルの名前欄
    // 地形を建てる：m_MapFile があれば読む（失敗したら生成）、無ければ seed から生成。実体・格子・記録・草のマス
    void BuildTerrain(std::vector<uint8_t>& grassMask);
    void LimitGrassToOasis(std::vector<uint8_t>& grassMask) const;   // 砂漠：草は水たまりの周りだけ
    // 砂の面（CollisionTestSceneSand.cpp）
    void BuildSandField();          // 地形の後（Build + 砂漠かどうか）
    void PushSand();                // PushWind の中：風・プレイヤーの足・陽炎の入力
    void StepSand();                // 描画の中、地形の前
    void UpdateFootprints(float dt); // gameplay：一歩を足跡にして、年と風で消す
    void RenderFootprints(const DirectX::SimpleMath::Vector3& sunDir);   // 描画の中、地形と不透明物の後（深度は読むだけ）
    // 遺跡の瘴気（CollisionTestSceneMiasma.cpp）
    void BuildMiasma();             // 地形の後（Build + 遺跡かどうか）
    void PushMiasma();              // PushWind の中：風・箱の中心
    void RenderMiasma();            // 描画の中、水の後・群れの重ね描きの前（1 歩 + 描く）
    // 古い地形を消して建て直し、後処理（置物の描画表・草・GPU の格子表・箱）まで行う（Terrain パネル・自動テスト）
    void RebuildTerrain();
    // トレーニング（実験場）のフィールド切替：
    // field 0 = 平地の実験場、1〜3 = その面の本番の地形（段々の台地・置物・照明・草）。プレイヤーは中央へ。
    // 無敵・MP 無限・湧き停止・箱 / 門 / 磁石なしのトレーニングのまま。戻り値 = メニューに出す一行
    std::wstring EnterTrainingField(int field, uint32_t seed = 0);   // seed 0 = 毎回違う。ステージ選択は決まった seed
    // 今ある報酬の箱と Boss の門を m_TerrainMap の placements へ（その種類がまだ 1 つも無い時だけ）
    void BakePlacements();

    // --- 面。どの面かで地形の見た目・照明・草・難度の下駄が変わる（World/StageConfig）---
    int m_StageIndex = 1;
    std::vector<DirectX::SimpleMath::Vector3> m_Torches;   // 遺跡の壁の松明（プレイヤーに近い物にだけ点光源を付ける）
    void SubmitTorchLights();
    // 前の面から引き継いだプレイヤー（g_RunCarry）を写す。引き継ぎが無ければ何もしない
    void ApplyRunCarry();
};
