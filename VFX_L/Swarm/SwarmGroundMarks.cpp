// ============================================================
// SwarmGroundMarks.cpp
// 地面の予告の印（自爆兵・隕石・警告の輪、突進の帯）。説明は SwarmGroundMarks.h
// ============================================================
#include "Swarm/SwarmGroundMarks.h"
#include "Swarm/SwarmDrawInputs.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Renderer/RenderStates.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr UINT kWarnGrid = 8;          // SwarmWarnRingVS の WARN_GRID（輪 1 つ = 8x8 の格子）
    constexpr UINT kChargeLineSegs = 24;   // SwarmChargeLineVS の LINE_SEGS

    template <class T>
    std::shared_ptr<T> LoadShader(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<T>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmGroundMarks] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }
}

bool SwarmGroundMarks::Initialize(ID3D11Device* device, ID3D11DeviceContext* context)
{
    m_Context = context;
    // 失敗してもその印が出ないだけ
    m_BomberRingVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmBomberRingVS.hlsl", "BomberRingVS");
    m_RingPS = LoadShader<PixelShader>(device, L"Shader/Swarm/SwarmBomberRingPS.hlsl", "BomberRingPS");
    m_DropRingVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmDropRingVS.hlsl", "DropRingVS");
    m_WarnRingVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmWarnRingVS.hlsl", "WarnRingVS");
    m_ChargeLineVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmChargeLineVS.hlsl", "ChargeLineVS");
    m_ChargeLinePS = LoadShader<PixelShader>(device, L"Shader/Swarm/SwarmChargeLinePS.hlsl", "ChargeLinePS");

    const uint32_t ringInit[4] = { 6, 0, 0, 0 };
    m_BomberRingArgs = Swarm::CreateDrawArgs(device, ringInit, 4);
    m_DashBomberRingArgs = Swarm::CreateDrawArgs(device, ringInit, 4);
    const uint32_t lineInit[4] = { kChargeLineSegs * 6, 0, 0, 0 };
    m_ChargeLineArgs = Swarm::CreateDrawArgs(device, lineInit, 4);
    m_WardenLineArgs = Swarm::CreateDrawArgs(device, lineInit, 4);
    m_GargoyleLineArgs = Swarm::CreateDrawArgs(device, lineInit, 4);

    // 警告の輪（CPU が毎フレーム書く。動的の StructuredBuffer）
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(Swarm::WarnCircle) * Swarm::kMaxWarnCircles;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bd.StructureByteStride = sizeof(Swarm::WarnCircle);
    if (FAILED(device->CreateBuffer(&bd, nullptr, &m_WarnCircleBuffer))) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_UNKNOWN;
    sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    sv.Buffer.NumElements = Swarm::kMaxWarnCircles;
    if (FAILED(device->CreateShaderResourceView(m_WarnCircleBuffer.Get(), &sv, &m_WarnCircleSRV))) return false;
    m_WarnCircleCount = 0;
    return m_BomberRingArgs && m_DashBomberRingArgs;
}

void SwarmGroundMarks::SetWarnCircles(const Swarm::WarnCircle* circles, int count)
{
    m_WarnCircleCount = 0;
    if (!m_WarnCircleBuffer || count <= 0) return;
    count = (std::min)(count, Swarm::kMaxWarnCircles);
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(m_Context->Map(m_WarnCircleBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, circles, sizeof(Swarm::WarnCircle) * count);
    m_Context->Unmap(m_WarnCircleBuffer.Get(), 0);
    m_WarnCircleCount = count;
}

void SwarmGroundMarks::CopyCounts(const SwarmDrawInputs& in)
{
    Swarm::CopyInstanceCount(in.context, m_BomberRingArgs.Get(), in.kindListUAVs[Swarm::kDrawListBomber]);
    Swarm::CopyInstanceCount(in.context, m_DashBomberRingArgs.Get(), in.kindListUAVs[Swarm::kDrawListDashBomber]);
    Swarm::CopyInstanceCount(in.context, m_ChargeLineArgs.Get(), in.kindListUAVs[Swarm::kDrawListCharger]);
    Swarm::CopyInstanceCount(in.context, m_WardenLineArgs.Get(), in.kindListUAVs[Swarm::kDrawListWarden]);
    Swarm::CopyInstanceCount(in.context, m_GargoyleLineArgs.Get(), in.kindListUAVs[Swarm::kDrawListGargoyle]);
}

// 自爆兵の輪 → 突進の帯 → 隕石の輪 → 警告の輪
void SwarmGroundMarks::Render(const SwarmDrawInputs& in, bool enemyLists)
{
    if (enemyLists)
    {
        RenderBomberRings(in);
        RenderChargeLines(in);
    }
    RenderDropRings(in);
    RenderWarnRings(in);
}

SwarmGroundMarks::GroundMarkCB SwarmGroundMarks::MakeCB(const SwarmDrawInputs& in, const Style& s)
{
    GroundMarkCB cb;
    cb.view = in.view;
    cb.proj = in.proj;
    cb.fill = s.fill;
    cb.edge = s.edge;
    cb.back = s.back;
    cb.edgeWidth = s.edgeWidth;
    cb.lift = s.lift;
    cb._pad[0] = cb._pad[1] = 0.0f;
    return cb;
}

void SwarmGroundMarks::BeginGroundPass()
{
    m_Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_Context->IASetInputLayout(nullptr);
    m_Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);

    auto& rs = RenderStates::Get();
    const float blendFactor[4] = { 0, 0, 0, 0 };
    m_Context->OMSetBlendState(rs.AlphaBlend(), blendFactor, 0xFFFFFFFF);
    m_Context->OMSetDepthStencilState(rs.DepthReadOnly(), 0);
    m_Context->RSSetState(rs.CullNone());
}

// ============================================================
// 点火した自爆兵の足元の輪
// 自爆兵 1 体につき 1 枚の地面の板（6 頂点、頂点バッファ無し）。数は自爆兵の一覧から間接引数で。
// 点火していない・死んだ分は VS が捨てる。premultiplied の AlphaBlend
// ============================================================
void SwarmGroundMarks::RenderBomberRings(const SwarmDrawInputs& in)
{
    if (!bomberRing.enabled || !m_BomberRingVS || !m_RingPS || !m_BomberRingArgs) return;

    GroundMarkCB cb = MakeCB(in, bomberRing);
    m_BomberRingVS->WriteBuffer(m_Context, 0, &cb);
    m_RingPS->WriteBuffer(m_Context, 0, &cb);
    // b2: centerAboveFeet（体の中心から足元までの高さ）、b4: 爆発半径と導火線の長さ
    m_BomberRingVS->WriteBuffer(m_Context, 2, in.ai);
    m_BomberRingVS->WriteBuffer(m_Context, 4, in.kind);

    m_BomberRingVS->SetSRV(m_Context, "enemies", in.enemies);
    m_BomberRingVS->SetSRV(m_Context, "enemyStates", in.enemyStates);
    m_BomberRingVS->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    m_RingPS->Bind(m_Context);
    BeginGroundPass();

    // 自爆兵の一覧、次に突撃爆弾兵の一覧（VS が種類で半径と導火線の長さを選ぶ）
    const struct { uint32_t list; ID3D11Buffer* args; } passes[] = {
        { Swarm::kDrawListBomber, m_BomberRingArgs.Get() },
        { Swarm::kDrawListDashBomber, m_DashBomberRingArgs.Get() },
    };
    for (const auto& pass : passes)
    {
        if (!pass.args) continue;
        m_BomberRingVS->SetSRV(m_Context, "bomberList", in.kindLists[pass.list]);
        m_BomberRingVS->Bind(m_Context);
        m_Context->DrawInstancedIndirect(pass.args, 0);
    }

    // 次のフレームの Compute が UAV として使うので外す
    m_BomberRingVS->UnbindSRVs(m_Context);
    RenderStates::Get().Restore(m_Context);
}

// ============================================================
// 突進の帯（溜めていない敵は VS が捨てる）。突撃兵、続けて鎖の番人・ガーゴイルの一覧から同じ帯
// ============================================================
void SwarmGroundMarks::RenderChargeLines(const SwarmDrawInputs& in)
{
    if (!chargeLine.enabled || !m_ChargeLineVS || !m_ChargeLinePS || !m_ChargeLineArgs || !in.heights) return;

    GroundMarkCB cb = MakeCB(in, chargeLine);
    m_ChargeLineVS->WriteBuffer(m_Context, 0, &cb);
    m_ChargeLinePS->WriteBuffer(m_Context, 0, &cb);
    m_ChargeLineVS->WriteBuffer(m_Context, 1, in.frame);   // 格子（高さ場を引く）
    m_ChargeLineVS->WriteBuffer(m_Context, 2, in.ai);      // 体の半径
    m_ChargeLineVS->WriteBuffer(m_Context, 4, in.kind);    // 溜めの長さ・突進の距離

    m_ChargeLineVS->SetSRV(m_Context, "enemies", in.enemies);
    m_ChargeLineVS->SetSRV(m_Context, "enemyStates", in.enemyStates);
    m_ChargeLineVS->SetSRV(m_Context, "chargerList", in.kindLists[Swarm::kDrawListCharger]);
    m_ChargeLineVS->SetSRV(m_Context, "enemyExtra", in.enemyExtra);
    m_ChargeLineVS->SetSRV(m_Context, "heights", in.heights);

    m_ChargeLineVS->Bind(m_Context);
    m_ChargeLinePS->Bind(m_Context);
    BeginGroundPass();

    m_Context->DrawInstancedIndirect(m_ChargeLineArgs.Get(), 0);
    if (m_WardenLineArgs)
    {
        m_ChargeLineVS->SetSRV(m_Context, "chargerList", in.kindLists[Swarm::kDrawListWarden]);
        m_ChargeLineVS->Bind(m_Context);
        m_Context->DrawInstancedIndirect(m_WardenLineArgs.Get(), 0);
    }
    if (m_GargoyleLineArgs)
    {
        m_ChargeLineVS->SetSRV(m_Context, "chargerList", in.kindLists[Swarm::kDrawListGargoyle]);
        m_ChargeLineVS->Bind(m_Context);
        m_Context->DrawInstancedIndirect(m_GargoyleLineArgs.Get(), 0);
    }

    m_ChargeLineVS->UnbindSRVs(m_Context);
    RenderStates::Get().Restore(m_Context);
}

// ============================================================
// 隕石（DROP の弾）が落ちる所の輪
// 弾の全スロットを 1 枚ずつ（6 頂点）。DROP でない・死んだ分は VS が捨てる。
// 着弾点は生成時に決めた軌道の終点（paths の p3）、半径は弾の hitArea の定義から
// ============================================================
void SwarmGroundMarks::RenderDropRings(const SwarmDrawInputs& in)
{
    if (!dropRing.enabled || !m_DropRingVS || !m_RingPS) return;

    GroundMarkCB cb = MakeCB(in, dropRing);
    m_DropRingVS->WriteBuffer(m_Context, 0, &cb);
    m_RingPS->WriteBuffer(m_Context, 0, &cb);
    m_DropRingVS->WriteBuffer(m_Context, 2, in.ai);   // b2: centerAboveFeet（着弾点から地面へ下ろす）

    m_DropRingVS->SetSRV(m_Context, "projectiles", in.projectiles);
    m_DropRingVS->SetSRV(m_Context, "projStates", in.projStates);
    m_DropRingVS->SetSRV(m_Context, "paths", in.paths);
    m_DropRingVS->SetSRV(m_Context, "motions", in.motions);
    m_DropRingVS->SetSRV(m_Context, "areaDefs", in.areaDefs);

    m_DropRingVS->Bind(m_Context);
    m_RingPS->Bind(m_Context);
    BeginGroundPass();

    m_Context->DrawInstanced(6, Swarm::kMaxProjectiles, 0, 0);

    m_DropRingVS->UnbindSRVs(m_Context);
    RenderStates::Get().Restore(m_Context);
}

// ============================================================
// CPU が置いた警告の輪（Boss のスラムなど）。輪 1 つ = 地面に載せた 8x8 の格子 1 枚（頂点バッファ無し）
// ============================================================
void SwarmGroundMarks::RenderWarnRings(const SwarmDrawInputs& in)
{
    if (!warnRing.enabled || m_WarnCircleCount <= 0 || !m_WarnRingVS || !m_RingPS || !in.heights) return;

    GroundMarkCB cb = MakeCB(in, warnRing);
    m_WarnRingVS->WriteBuffer(m_Context, 0, &cb);
    m_RingPS->WriteBuffer(m_Context, 0, &cb);
    m_WarnRingVS->WriteBuffer(m_Context, 1, in.frame);   // b1: 格子（高さ場を引く）
    m_WarnRingVS->SetSRV(m_Context, "circles", m_WarnCircleSRV.Get());
    m_WarnRingVS->SetSRV(m_Context, "heights", in.heights);

    m_WarnRingVS->Bind(m_Context);
    m_RingPS->Bind(m_Context);
    BeginGroundPass();

    m_Context->DrawInstanced(kWarnGrid * kWarnGrid * 6, (UINT)m_WarnCircleCount, 0, 0);

    m_WarnRingVS->UnbindSRVs(m_Context);   // 高さ場は Compute が書くので外す
    RenderStates::Get().Restore(m_Context);
}
