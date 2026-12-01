// ============================================================
// CollisionTestSceneField.cpp
// CollisionTestScene のフィールドの物:
//   世界の風を配る・突風の風源・報酬の箱 / Boss の門 / 磁石の置き直し・置物の下と袋小路のマスを雑魚用に塞ぐ
// ============================================================
#include "Scene/CollisionTestScene.h"
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmWindSources.h"
#include "Swarm/SwarmGroundEmit.h"
#include "Component/TransformComponent.h"
#include "Component/ColliderComponent.h"
#include "Component/RigidbodyComponent.h"
#include "Component/InteractableComponent.h"
#include "Player/PlayerStatsComponent.h"
#include "VFX_Editor/VFXId.h"
#include "World/ClimbMap.h"
#include "Graphics/Renderer/TerrainSurface.h"

// ============================================================
// 草の下の地面を暗くする（葉の間から地面が明るく透けないように）：
// 草の「生やす所」の図（GrassRenderer::GetGroundSRV の a）を地面の材質（TerrainSurface）へ渡す。
// 草を建て直す度に呼ぶ（SRV が作り直される）。草が切れていれば外す
// ============================================================
void CollisionTestScene::ApplyGrassCover()
{
    const bool on = m_Grass.GetSettings().enabled;
    TerrainSurface::Get().SetGrassCover(on ? m_Grass.GetGroundSRV() : nullptr,
        Vector2(m_Grid.OriginX(), m_Grid.OriginZ()), Vector2(m_Grid.WorldWidth(), m_Grid.WorldDepth()));
}

// ============================================================
// 凍った池：氷は水面の高さ、池の底はその下なので、凍っている間はプレイヤーを氷の上に立たせる。
// 物理の後に毎フレーム足を氷の高さへ上げる（融けたら何もしない = 普段どおり池の底へ落ちる）。
// 跳んでいる間は足が氷より上なので触らない
// ============================================================
void CollisionTestScene::ApplyIceFloor()
{
    if (!m_Registry.IsValid(m_Player) || !m_Registry.Has<RigidbodyComponent>(m_Player)
        || !m_Registry.Has<PlayerStatsComponent>(m_Player)) return;
    auto& tf = m_Registry.Get<TransformComponent>(m_Player);
    m_Water.SetIceProbe(tf.position);
    float surface = 0.0f;
    if (!m_Water.WaterAt(tf.position.x, tf.position.z, surface) || !m_Water.FrozenAt(tf.position.x, tf.position.z)) return;
    const auto& stats = m_Registry.Get<PlayerStatsComponent>(m_Player);
    const float toFeet = stats.height * 0.5f + stats.radius;
    const float feet = tf.position.y - toFeet;
    if (feet >= surface) return;
    tf.position.y = surface + toFeet;
    auto& rb = m_Registry.Get<RigidbodyComponent>(m_Player);
    rb.velocity.y = (std::max)(rb.velocity.y, 0.0f);
    rb.isGrounded = true;
    rb.groundNormal = Vector3(0.0f, 1.0f, 0.0f);
}

// ============================================================
// 世界の風：WeatherSystem が作った 1 つの風を、草・マント・粒子へ配る。
// ============================================================
void CollisionTestScene::PushWind()
{
    // 天候の Update は粒子の Flush の後なので、ここで配るのは 1 フレーム前の風（風はゆっくりしか変わらない）
    const WindState& wind = m_Weather.Wind();
    m_Grass.SetWind(wind);
    m_ClothChainSystem.wind = wind;
    m_ClothChainSystem.windTime = m_Grass.Time();
    m_ClothChainSystem.localWind = &m_Swarm->Wind().Local();   // 竜巻・渦・砂旋・突風にマントも巻かれる
    m_ParticleSystem.SetWind(wind, m_Grass.Time());
    m_ParticleSystem.SetWindSources(m_Swarm->Wind().SRV());   // 砂旋の風源（煙が周りを回る）
    m_Debris.SetWind(wind, m_Grass.Time());   // 落ち葉（強い風で舞う）
    m_WindTrees.SetWind(wind, m_Grass.Time());   // 木（草と同じ波）
    m_Clouds.SetBiome((int)m_TerrainConfig.biome);
    m_Clouds.Update(wind, m_Grass.Time());    // 雲の影も風下へ流れる
    m_Dandelions.SetWind(wind, m_Grass.Time());   // タンポポ（強い風で綿毛がほどける）
    // 水面：草と同じ 2 つの突風の波で、風の強い所だけさざ波が立つ。雨 = 雨粒の波紋、砂嵐 = 濁り
    {
        const auto& gs = m_Grass.GetSettings();
        const float a = DirectX::XMConvertToRadians(gs.wave2Angle);
        const Vector2 d(wind.dir.x * std::cos(a) - wind.dir.y * std::sin(a), wind.dir.x * std::sin(a) + wind.dir.y * std::cos(a));
        m_Water.SetWind(wind, m_Grass.Time(),
            DirectX::SimpleMath::Vector4(d.x, d.y, wind.waveScale * gs.wave2ScaleMul, wind.waveSpeed * gs.wave2SpeedMul),
            std::clamp(gs.wave2Weight, 0.0f, 1.0f));
        const bool sand = m_Weather.CurrentKind() == WeatherSystem::Kind::Sandstorm;
        m_Water.SetWeather(m_Weather.RainIntensity(), sand ? m_Weather.Intensity() : 0.0f);
        m_Water.SetSky(m_Lighting.SkyZenith(), m_Lighting.SkyHorizon());
    }

    // 草の火：風下へ広がる、雨で消える。燃えているマスからの粒子は SwarmSystem の Flush が出す
    m_GrassFire.SetWind(wind);
    m_GrassFire.SetRain(m_Weather.RainIntensity());
    GroundEmitInput fire;
    CameraBase* cam = GetCamera();
    if (cam && m_GrassFire.FillEmitInput(fire, cam->GetPosition(), m_Grass.GetGroundSRV(), m_Grass.GetHeightSRV()))
        m_Swarm->GroundEmit().SetGrassFire(&fire);
    else
        m_Swarm->GroundEmit().SetGrassFire(nullptr);

    // 燃えている草は敵を焼く（プレイヤーは傷付かない）。魔法威力が掛かる
    const auto& fs = m_GrassFire.GetSettings();
    float power = 1.0f;
    if (m_Registry.IsValid(m_Player) && m_Registry.Has<PlayerStatsComponent>(m_Player))
        power = m_Registry.Get<PlayerStatsComponent>(m_Player).spellPower;
    m_Swarm->SetGrassFireDamage(m_GrassFire.GetSRV(), m_GrassFire.MapOrigin(), m_GrassFire.MapSize(),
        fs.fireDps * fs.fireTick * power, fs.fireTick);
    m_Swarm->SetIceMaps(m_Water.GetIceSRV(), m_Water.GetPondTopSRV());
    PushSand();   // 砂漠の砂の面：風・足・陽炎
    PushMiasma(); // 遺跡の瘴気：風・箱の中心
    // 風の格子：プレイヤーの足元を中心に。天気の風の一部で残った風が風下へ流れる
    if (const Vector3* fp = PlayerPos())
        m_WindGrid.SetCenter(Vector3(fp->x, fp->y - m_Swarm->GetAIParams().centerAboveFeet, fp->z), Vector2(wind.Velocity(m_Grass.Time(), fp->x, fp->z).x, wind.Velocity(m_Grass.Time(), fp->x, fp->z).z));
}

// ============================================================
// 突風を風源にする：渦の中心は身前 0.9m、
// 届く距離 = 範囲の半径（突風 3.4m）、縁の接線 11 m/s + 芯の上昇 3.5 m/s + 吸い込み 1.2 m/s + 風下へ 11 m/s の押し、
// 0.8 秒（sin で出入り）。草・落ち葉・煙・風を受ける粒子が同じ風に巻かれる。向き無し（円盤）なら押さない
// ============================================================
void CollisionTestScene::AddGustWindBurst(const Vector3& pos, const Vector2& dir, float length, float radius, bool self)
{
    SwarmWindSources::Burst b;
    const bool hasDir = dir.LengthSquared() > 1e-4f;
    b.pos = hasDir ? pos + Vector3(dir.x, 0.0f, dir.y) * 0.9f : pos;
    // 前へ吹く物の届く距離 = 範囲の半径（突風 3.4m。拡大鏡で広がれば一緒に）
    b.radius = hasDir ? radius : (std::max)(length, 2.0f);
    b.swirl = 11.0f;
    b.updraft = 3.5f;
    b.inflow = 1.2f;
    b.dir = hasDir ? dir : Vector2::Zero;
    b.push = hasDir ? 11.0f : 0.0f;
    b.life = 0.8f;
    b.self = self;
    m_Swarm->Wind().AddBurst(b);
}

void CollisionTestScene::RespawnCrates()
{
    const Vector3* p = PlayerPos();
    // 三層のフィールドでは山頂・洞窟にも箱を置く（登る・潜るご褒美）
    // 地図に置いてある機能付きの置き物（MapData::Placement、地図エディタ）。ある種類はその通りに、無い種類は seed から
    std::vector<DirectX::SimpleMath::Vector4> fixedCrates;
    DirectX::SimpleMath::Vector4 fixedGate;
    bool hasFixedGate = false;
    for (const auto& pl : m_TerrainMap.placements)
    {
        const DirectX::SimpleMath::Vector4 v(pl.pos.x, pl.pos.y, pl.pos.z, pl.yawDeg);
        if (pl.type == MapData::kPlaceBossGate) { fixedGate = v; hasFixedGate = true; }
        else fixedCrates.push_back(v);
    }
    m_Crates.Spawn(m_Registry, m_Grid, p ? *p : Vector3::Zero, m_TerrainConfig.seed, m_Interaction,
        &m_TerrainLayout.summitCells, &m_TerrainLayout.mineCells, &fixedCrates);
    // Boss を呼ぶ門・磁石も同じ時に置き直す（地形が変わると前の場所は歩けないかもしれない）。
    // 門は洞窟の一番奥（無ければ従来通りプレイヤーの周り）。面は洞窟の真ん中の方（洞の中から近づく）
    Vector3 mineMid;
    for (int i : m_TerrainLayout.mineCells) mineMid += m_Grid.CellToWorld(i % m_Grid.Width(), i / m_Grid.Width());
    const bool hasMine = !m_TerrainLayout.mineCells.empty();
    if (hasMine) mineMid /= (float)m_TerrainLayout.mineCells.size();
    m_Stage.SpawnPortal(m_Registry, m_Grid, p ? *p : Vector3::Zero, m_TerrainConfig.seed, m_Interaction,
        m_TerrainLayout.hasMineDeep ? &m_TerrainLayout.mineDeep : nullptr, hasMine ? &mineMid : nullptr,
        hasFixedGate ? &fixedGate : nullptr);
    // 石の拱の間の渦（粒子。門の向きに回す）。Boss を呼ぶと UpdateGameplay が止める
    if (m_PortalVfx) m_AreaVFX.StopInstance(m_PortalVfx);
    m_PortalVfx = 0;
    if (m_Registry.IsValid(m_Stage.GetPortal()))
    {
        m_PortalVfx = m_AreaVFX.Play(VFXDatabase::GetFile(VFXId::BossPortal), m_Stage.GetPortalCenter(), 1.0e9f, false, m_VFXContext);
        if (m_PortalVfx) m_AreaVFX.RotateInstance(m_PortalVfx, m_Stage.GetPortalYaw());
    }
    m_Pickups.Reset(m_Registry, m_Grid, p ? *p : Vector3::Zero, m_TerrainConfig.seed);
    BlockPropCells();
}

// ============================================================
// 置物の下のマスを雑魚用に塞ぐ。
// Boss の門の柱の衝突はプレイヤーにしか効かず、GPU の雑魚は格子しか見ないので素通りしてしまう。
// 木・岩と同じく、衝突の箱が掛かるマスを塞ぐ（元から塞がっていたマスは覚えない = 戻さない）。
// 報酬の箱は衝突の箱が無いので塞がない
// ============================================================
void CollisionTestScene::BlockPropCells()
{
    const int W = m_Grid.Width();
    for (const auto& b : m_PropBlocks)
        for (int c : b.cells) m_Grid.SetWalkable(c % W, c / W, true);
    m_PropBlocks.clear();

    auto block = [&](Entity e)
        {
            if (!m_Registry.IsValid(e) || !m_Registry.Has<ColliderComponent>(e) || !m_Registry.Has<TransformComponent>(e))
                return;
            const auto& col = m_Registry.Get<ColliderComponent>(e);
            const Vector3 c = m_Registry.Get<TransformComponent>(e).position + col.offset;
            const Vector3 h = col.halfExtents;
            int x0, z0, x1, z1;
            m_Grid.WorldToCell(c - h, x0, z0);
            m_Grid.WorldToCell(c + h, x1, z1);
            PropBlock b{ e, {} };
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    if (m_Grid.IsWalkable(x, z))
                    {
                        m_Grid.SetWalkable(x, z, false);
                        b.cells.push_back(z * W + x);
                    }
            m_PropBlocks.push_back(std::move(b));
        };
    for (Entity e : m_Stage.GetPortalPillars()) block(e);
    m_Swarm->RefreshWalkable(m_Grid);
}

// ============================================================
// 雑魚が登れる障害物（登れないと安全地帯ができる）。
// 場内の岩・木の幹・遺跡の部屋の壁・岩柱の上面を GridWorld へ（SwarmSystem::UploadTerrain が雑魚用の格子と流れ場に使う）。
// 地形の記録（m_TerrainMap）から作るので、地形を作った / 読んだ / 差し替えた後、GPU へ上げる直前に呼ぶ
// ============================================================
void CollisionTestScene::BuildClimbMap()
{
    // TEMP-TEST: VFXL_NO_CLIMB=1 = 登らない（以前の動き、soak の比較用）
    char env[8];
    if (GetEnvironmentVariableA("VFXL_NO_CLIMB", env, sizeof(env)) > 0)
    {
        m_Grid.ClearClimb();
        m_Swarm->GetKindParams().climbSpeed = 0.0f;
        m_Swarm->GetFlowField().allowClimb = false;
        std::cout << "[Climb] disabled (VFXL_NO_CLIMB)" << std::endl;
        return;
    }
    const ClimbMap::Stats st = ClimbMap::Build(m_TerrainMap, m_Grid);
    std::cout << "[Climb] climbable cells " << st.cells << " (outer blocked " << st.outerCells
        << ", raised height cells " << st.raisedFine << ", highest top " << st.maxTop << " m)" << std::endl;
}

// ============================================================
// 山頂の凹み・崖と木 / 台地に囲まれた所など、フィールドの真ん中（開始時の場所）へ歩いて行けない歩けるマスがあると、
// そこに湧いた雑魚はフローフィールドの答えが無く、何分でもその場に留まっていた（3 面 × 10 分で 54 件）。
// 雑魚と同じ規則（FlowField：崖は上れない、下りは飛び降り）で真ん中を目標に解き、届かないマスを塞ぐ
// （湧かない・入らない）。地形を作った直後、GPU へ上げる前に呼ぶ
// ============================================================
void CollisionTestScene::BlockUnreachablePockets()
{
    const int W = m_Grid.Width(), D = m_Grid.Depth();
    if (W <= 0 || D <= 0) return;
    std::vector<uint8_t> walk((size_t)W * D);
    std::vector<float> hgt((size_t)W * D);
    for (int z = 0; z < D; ++z)
        for (int x = 0; x < W; ++x)
        {
            walk[(size_t)z * W + x] = m_Grid.IsWalkable(x, z) ? 1 : 0;
            const Vector3 c = m_Grid.CellToWorld(x, z);
            hgt[(size_t)z * W + x] = m_Grid.SampleHeight(c.x, c.z);
        }
    FlowField ff;
    ff.SetGrid(W, D, walk, hgt, m_Grid.Heights(), GridWorld::kHeightSub);
    if (!ff.Build(W / 2, D / 2)) return;
    const auto& cost = ff.Costs();
    int blocked = 0;
    for (size_t i = 0; i < cost.size() && i < walk.size(); ++i)
        if (walk[i] && cost[i] > 1e30f)
        {
            m_Grid.BlockArea((int)(i % W), (int)(i / W), 1, 1);
            ++blocked;
        }
    std::cout << "[Terrain] unreachable pockets blocked: " << blocked << " cells" << std::endl;
}

void CollisionTestScene::UpdatePropBlocks()
{
    const int W = m_Grid.Width();
    bool changed = false;
    for (auto it = m_PropBlocks.begin(); it != m_PropBlocks.end();)
    {
        if (m_Registry.IsValid(it->entity)) { ++it; continue; }
        for (int c : it->cells) m_Grid.SetWalkable(c % W, c / W, true);
        it = m_PropBlocks.erase(it);
        changed = true;
    }
    if (changed) m_Swarm->RefreshWalkable(m_Grid);
}
