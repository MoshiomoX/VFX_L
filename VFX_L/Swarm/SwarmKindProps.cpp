// ============================================================
// SwarmKindProps.cpp
// 盾兵の盾・トゲ玉の体・砂潜りの砂の山・凍った敵の氷。説明は SwarmKindProps.h
// 動き（溜め・突進・凍結・転がり）と当たり（盾の装甲）は CS 側
// ============================================================
#include "Swarm/SwarmKindProps.h"
#include "Swarm/SwarmDrawInputs.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Renderer/RenderStates.h"
#include "Graphics/Renderer/Renderer.h"   // MVPBuffer
#include "Graphics/Model/Model.h"
#include "Graphics/Material/Material.h"
#include "Graphics/Mesh/Mesh.h"
#include "Graphics/PrimitiveBuilder.h"
#include "Manager/ResourceManager.h"
#include "ResourcePaths.h"

using namespace DirectX::SimpleMath;

namespace
{
    template <class T>
    std::shared_ptr<T> LoadShader(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<T>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmKindProps] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }

    // エフェクトのモデルを読む。網が無ければ null
    std::shared_ptr<Model> LoadPropModel(const char* path)
    {
        auto model = ResourceManager::Get().LoadModel(path);
        if (!model || model->GetSubMeshes().empty())
        {
            std::cout << "[SwarmKindProps] prop mesh missing: " << path << std::endl;
            return nullptr;
        }
        return model;
    }
}

// テクスチャの無い Material は Bind で既定の白を t0 に入れる → 色は VS の頂点色だけで出る
bool SwarmKindProps::MakeProp(ID3D11Device* device, Prop& p, const std::shared_ptr<PixelShader>& ps)
{
    p.drawArgs.clear();
    if (!p.model) return false;
    p.material = std::make_shared<Material>();
    p.material->SetVertexShader(p.vs);
    p.material->SetPixelShader(ps);
    for (const auto& sub : p.model->GetSubMeshes())
    {
        if (!sub.mesh) { p.drawArgs.emplace_back(); continue; }
        const uint32_t init[5] = { sub.mesh->GetIndexCount(), 0, 0, 0, 0 };
        p.drawArgs.push_back(Swarm::CreateDrawArgs(device, init, 5));
    }
    return true;
}

bool SwarmKindProps::Initialize(ID3D11Device* device, ID3D11DeviceContext* context, std::shared_ptr<PixelShader> enemyPS)
{
    m_Context = context;
    m_Shield.vs = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmShieldVS.hlsl", "ShieldVS");
    m_Ice.vs = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmIceVS.hlsl", "IceVS");
    m_SpikeBall.vs = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmSpikeBallVS.hlsl", "SpikeBallVS");
    m_Mound.vs = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmMoundVS.hlsl", "MoundVS");
    if (!enemyPS) return false;

    if (m_Shield.vs) m_Shield.model = LoadPropModel(Res::VFX::TowerShield);
    if (m_Ice.vs) m_Ice.model = LoadPropModel(Res::VFX::IceSpikes);
    // トゲ玉：半径 1、砂色の球 + 褐色のトゲ
    if (m_SpikeBall.vs)
        m_SpikeBall.model = PrimitiveBuilder::CreateSpikeBall(device, 1.0f, 0.45f, 26,
            { 0.60f, 0.47f, 0.27f, 1.0f }, { 0.30f, 0.21f, 0.12f, 1.0f });
    // 砂潜りの砂の山：単位球（砂色）。VS が (半径, 高さ, 半径) に潰して足元に置く
    if (m_Mound.vs)
        m_Mound.model = PrimitiveBuilder::CreateSphere(device, 1.0f, { 0.72f, 0.58f, 0.36f, 1.0f }, 10);

    const bool shield = MakeProp(device, m_Shield, enemyPS);
    const bool ice = MakeProp(device, m_Ice, enemyPS);
    const bool spike = MakeProp(device, m_SpikeBall, enemyPS);
    const bool mound = MakeProp(device, m_Mound, enemyPS);
    return shield && ice && spike && mound;
}

void SwarmKindProps::CopyCounts(Prop& p, ID3D11UnorderedAccessView* list)
{
    for (auto& args : p.drawArgs)
        Swarm::CopyInstanceCount(m_Context, args.Get(), list);
}

void SwarmKindProps::CopyCounts(const SwarmDrawInputs& in)
{
    CopyCounts(m_Shield, in.kindListUAVs[Swarm::kDrawListShield]);
    CopyCounts(m_SpikeBall, in.spikeBallListUAV);
    CopyCounts(m_Mound, in.kindListUAVs[Swarm::kDrawListBurrower]);
    CopyCounts(m_Ice, in.aliveListUAV);
}

void SwarmKindProps::Draw(Prop& p)
{
    const auto& subs = p.model->GetSubMeshes();
    for (size_t i = 0; i < subs.size() && i < p.drawArgs.size(); ++i)
        if (subs[i].mesh && p.drawArgs[i])
            subs[i].mesh->DrawIndexedInstancedIndirect(m_Context, p.drawArgs[i].Get(), 0);
}

void SwarmKindProps::RenderBodies(const SwarmDrawInputs& in)
{
    RenderShields(in);
    RenderSpikeBalls(in);
    RenderMounds(in);
}

// ============================================================
// 盾兵の盾（深度とステンシル 2 を書く = 赤い陣営の縁取りが盾まで回る）
// ============================================================
void SwarmKindProps::RenderShields(const SwarmDrawInputs& in)
{
    if (!shieldLook.enabled || !m_Shield.Ready()) return;

    m_Shield.material->Bind(m_Context);
    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();
    m_Context->PSSetSamplers(0, 1, &samp);

    MVPBuffer cb;   // World は単位行列のまま
    cb.View = in.view;
    cb.Projection = in.proj;
    VertexShader* vs = m_Shield.vs.get();
    vs->WriteBuffer(m_Context, 0, &cb);
    vs->WriteBuffer(m_Context, 2, in.ai);     // 体の半径（足元の高さ）・被弾の閃光
    vs->WriteBuffer(m_Context, 5, in.kind);   // 体格・凍結の色

    // 盾の中心を hold に置き、高さが shieldLook.height になる倍率
    const Vector3 bmin = m_Shield.model->GetBoundsMin(), bmax = m_Shield.model->GetBoundsMax();
    const float h = (std::max)(bmax.y - bmin.y, 1e-4f);
    PropMeshCB p = {};
    p.anchor = (bmin + bmax) * 0.5f;
    p.scale = shieldLook.height / h;
    p.hold = shieldLook.hold;
    p.yaw = DirectX::XMConvertToRadians(shieldLook.yawDeg);
    p.tint = shieldLook.tint;
    p.param = shieldLook.bob;
    p.alpha = 1.0f;
    vs->WriteBuffer(m_Context, 4, &p);

    vs->SetSRV(m_Context, "enemies", in.enemies);
    vs->SetSRV(m_Context, "enemyStates", in.enemyStates);
    vs->SetSRV(m_Context, "shieldList", in.kindLists[Swarm::kDrawListShield]);
    vs->SetSRV(m_Context, "enemyStatus", in.enemyStatus);
    vs->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    // 板のような薄い盾なので裏も描く
    m_Context->RSSetState(RenderStates::Get().CullNone());
    Draw(m_Shield);
    m_Context->RSSetState(RenderStates::Get().CullBack());

    // 次のフレームの Compute が UAV として使うので外す
    vs->UnbindSRVs(m_Context);
}

// ============================================================
// トゲ玉の体（盾の後、ステンシル 2 のまま）。
// 雑魚のメッシュは描かず（CompactCS が mobList に入れない）、球 + トゲを体格に合わせて拡大し、
// MoveCS が積み上げた向き（enemyRoll）で回して描く。色は頂点色 × spikeBallLook.tint
// ============================================================
void SwarmKindProps::RenderSpikeBalls(const SwarmDrawInputs& in)
{
    if (!spikeBallLook.enabled || !m_SpikeBall.Ready()) return;

    m_SpikeBall.material->Bind(m_Context);
    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();
    m_Context->PSSetSamplers(0, 1, &samp);

    MVPBuffer cb;   // World は単位行列のまま
    cb.View = in.view;
    cb.Projection = in.proj;
    VertexShader* vs = m_SpikeBall.vs.get();
    vs->WriteBuffer(m_Context, 0, &cb);
    vs->WriteBuffer(m_Context, 2, in.ai);     // 体の半径（足元の高さ）・被弾の閃光
    vs->WriteBuffer(m_Context, 5, in.kind);   // 体格・凍結の色

    PropMeshCB p = {};
    p.anchor = Vector3::Zero;
    p.scale = spikeBallLook.radius;                        // メッシュの半径 1 → m（体格 1 の時）
    p.hold = Vector3(0.0f, spikeBallLook.radius, 0.0f);    // 中心 = 足元 + 半径
    p.yaw = 0.0f;
    p.tint = spikeBallLook.tint;
    p.param = 0.0f;   // 転がる速さは MoveCS へ（KindCB::spikeBallRollPerMeter）
    p.alpha = 1.0f;
    vs->WriteBuffer(m_Context, 4, &p);

    vs->SetSRV(m_Context, "enemies", in.enemies);
    vs->SetSRV(m_Context, "enemyStates", in.enemyStates);
    vs->SetSRV(m_Context, "spikeBallList", in.spikeBallList);
    vs->SetSRV(m_Context, "enemyRoll", in.enemyRoll);   // 転がった向き（MoveCS が積み上げる）
    vs->SetSRV(m_Context, "enemyStatus", in.enemyStatus);
    vs->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    Draw(m_SpikeBall);

    vs->UnbindSRVs(m_Context);
}

// ============================================================
// 砂潜りの砂の山（トゲ玉の後、ステンシル 2 のまま）。
// 潜っている間は体が地面の下（SwarmEnemyVS）なので、代わりに足元の低い丘を描く。出ている間は VS が畳む
// ============================================================
void SwarmKindProps::RenderMounds(const SwarmDrawInputs& in)
{
    if (!moundLook.enabled || !m_Mound.Ready()) return;

    m_Mound.material->Bind(m_Context);
    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();
    m_Context->PSSetSamplers(0, 1, &samp);

    MVPBuffer cb;   // World は単位行列のまま
    cb.View = in.view;
    cb.Projection = in.proj;
    VertexShader* vs = m_Mound.vs.get();
    vs->WriteBuffer(m_Context, 0, &cb);
    vs->WriteBuffer(m_Context, 2, in.ai);     // 体の半径（足元の高さ）
    vs->WriteBuffer(m_Context, 5, in.kind);   // 体格・出ている秒

    PropMeshCB p = {};
    p.anchor = Vector3::Zero;
    p.scale = moundLook.radius;
    p.hold = Vector3(0.0f, moundLook.height, 0.0f);
    p.yaw = 0.0f;
    p.tint = moundLook.tint;
    p.param = moundLook.bob;
    p.alpha = 1.0f;
    vs->WriteBuffer(m_Context, 4, &p);

    vs->SetSRV(m_Context, "enemies", in.enemies);
    vs->SetSRV(m_Context, "enemyStates", in.enemyStates);
    vs->SetSRV(m_Context, "burrowerList", in.kindLists[Swarm::kDrawListBurrower]);
    // enemyStatus は SwarmMoundVS が読まないので渡さない（渡すと毎フレーム「SRV not found」が出る）
    vs->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    Draw(m_Mound);

    vs->UnbindSRVs(m_Context);
}

// ============================================================
// 凍った敵の氷（不透明物の最後。半透明・深度は読むだけ）。
// 生きている敵の一覧から間接描画で、前後の 2 つの塊を 1 回ずつ。凍っていない槽は VS が畳む
// ============================================================
void SwarmKindProps::RenderIce(const SwarmDrawInputs& in)
{
    if (!iceLook.enabled || !m_Ice.Ready() || !in.aliveList) return;

    m_Ice.material->Bind(m_Context);
    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();
    m_Context->PSSetSamplers(0, 1, &samp);

    MVPBuffer cb;   // World は単位行列のまま
    cb.View = in.view;
    cb.Projection = in.proj;
    VertexShader* vs = m_Ice.vs.get();
    vs->WriteBuffer(m_Context, 0, &cb);
    vs->WriteBuffer(m_Context, 1, in.frame);   // 池の大きさ
    vs->WriteBuffer(m_Context, 2, in.ai);      // 体の半径（足元の高さ）
    vs->WriteBuffer(m_Context, 5, in.kind);    // 体格

    // 塊の底の中心を足元に置き、高さが iceLook.height になる倍率
    const Vector3 bmin = m_Ice.model->GetBoundsMin(), bmax = m_Ice.model->GetBoundsMax();
    const float h = (std::max)(bmax.y - bmin.y, 1e-4f);
    PropMeshCB p = {};
    p.anchor = Vector3((bmin.x + bmax.x) * 0.5f, bmin.y, (bmin.z + bmax.z) * 0.5f);
    p.scale = iceLook.height / h;
    p.hold = Vector3(iceLook.spread, iceLook.sink, 0.0f);
    p.tint = iceLook.color;
    p.alpha = iceLook.alpha;

    vs->SetSRV(m_Context, "enemies", in.enemies);
    vs->SetSRV(m_Context, "enemyStates", in.enemyStates);
    vs->SetSRV(m_Context, "aliveList", in.aliveList);
    vs->SetSRV(m_Context, "enemyStatus", in.enemyStatus);
    vs->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    auto& rs = RenderStates::Get();
    const float bf[4] = { 0, 0, 0, 0 };
    m_Context->OMSetBlendState(rs.AlphaBlend(), bf, 0xFFFFFFFF);   // 乗算済み: 色は足され、alpha 分だけ奥が消える
    m_Context->OMSetDepthStencilState(rs.DepthReadOnly(), 0);
    for (int variant = 0; variant < 2; ++variant)   // 前の塊 / 後ろの塊（VS の g_PropParam）
    {
        p.param = (float)variant;
        vs->WriteBuffer(m_Context, 4, &p);
        Draw(m_Ice);
    }
    m_Context->OMSetBlendState(rs.Opaque(), bf, 0xFFFFFFFF);
    m_Context->OMSetDepthStencilState(rs.DepthDefault(), 0);

    vs->UnbindSRVs(m_Context);
}
