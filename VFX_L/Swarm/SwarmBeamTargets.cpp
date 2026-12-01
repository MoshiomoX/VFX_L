// ============================================================
// SwarmBeamTargets.cpp
// 光線の標的探し（1 チャンネル 1 グループ）と、その答えの読み戻し
// ============================================================
#include "Swarm/SwarmBeamTargets.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"

using namespace DirectX::SimpleMath;

void SwarmBeamTargets::Set(uint32_t ch, uint32_t cmd, const Vector3& origin, const Vector3& dir,
    float length, const Vector3& seek, uint32_t serial, const uint32_t* exclude)
{
    if (ch >= Swarm::kMaxBeams) return;
    m_CB.origin[ch] = { origin.x, origin.y, origin.z, 0.0f };
    m_CB.dir[ch] = { dir.x, dir.y, dir.z, length };
    m_CB.seek[ch] = { seek.x, seek.y, seek.z, 0.0f };
    m_CB.cmd[ch].cmd = cmd;
    m_CB.cmd[ch].serial = serial;
    Swarm::BeamTargetExclude ex;
    if (exclude)
        for (int k = 0; k < 3; ++k) ex.slot[k] = exclude[k];
    m_CB.exclude[ch] = ex;
}

bool SwarmBeamTargets::Get(uint32_t ch, uint32_t serial, Vector3& pos) const
{
    if (ch >= Swarm::kMaxBeams) return false;
    const Swarm::BeamTarget& t = m_Targets[ch];
    if (t.serial != serial || t.valid == 0) return false;
    pos = { t.pos[0], t.pos[1], t.pos[2] };
    return true;
}

int SwarmBeamTargets::Query(uint32_t ch, uint32_t serial, Vector3& pos, uint32_t& slot) const
{
    if (ch >= Swarm::kMaxBeams) return -1;
    const Swarm::BeamTarget& t = m_Targets[ch];
    if (t.serial != serial) return -1;
    if (t.valid == 0) return 0;
    pos = { t.pos[0], t.pos[1], t.pos[2] };
    slot = t.slot;
    return 1;
}

bool SwarmBeamTargets::CreateBuffers(ID3D11Device* device, ID3D11DeviceContext* ctx)
{
    // チャンネル毎 32B（RAW）。slot = 0xFFFFFFFF・serial 0 で始める（どの光線の答えでもない）
    const UINT bytes = sizeof(Swarm::BeamTarget) * Swarm::kMaxBeams;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = bytes;
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    if (FAILED(device->CreateBuffer(&bd, nullptr, &m_Buffer)))
    {
        std::cout << "[Error] SwarmSystem: beamTargets raw buffer failed" << std::endl;
        return false;
    }
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
    ud.Format = DXGI_FORMAT_R32_TYPELESS;
    ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
    ud.Buffer.NumElements = bytes / 4;
    if (FAILED(device->CreateUnorderedAccessView(m_Buffer.Get(), &ud, &m_UAV)))
    {
        std::cout << "[Error] SwarmSystem: beamTargets raw UAV failed" << std::endl;
        return false;
    }
    const UINT zero[4] = { 0, 0, 0, 0 };
    ctx->ClearUnorderedAccessViewUint(m_UAV.Get(), zero);
    if (!m_Staging.Create(device, bytes)) return false;
    m_CB = {};
    for (auto& t : m_Targets) t = {};
    return true;
}

bool SwarmBeamTargets::LoadShader(ID3D11Device* device)
{
    auto cs = std::make_shared<ComputeShader>();
    const HRESULT hr = ShaderPath::Load(cs.get(), device, L"Shader/Swarm/SwarmBeamTargetCS.hlsl");
    std::cout << "[SwarmSystem] BeamTargetCS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    m_CS = SUCCEEDED(hr) ? cs : nullptr;
    return m_CS != nullptr;
}

void SwarmBeamTargets::Dispatch(ID3D11DeviceContext* ctx, Swarm::FrameCB& frame, ID3D11ShaderResourceView* enemies,
    ID3D11ShaderResourceView* enemyStates, ID3D11ShaderResourceView* enemyExtra)
{
    if (!m_CS || !m_Buffer) return;
    bool any = false;
    for (uint32_t ch = 0; ch < Swarm::kMaxBeams; ++ch)
        any |= (m_CB.cmd[ch].cmd != Swarm::kBeamTargetIdle);
    if (!any) return;

    m_CS->WriteBuffer(ctx, 0, &frame);
    m_CS->WriteBuffer(ctx, 4, &m_CB);
    m_CS->Bind(ctx);
    m_CS->SetSRV(ctx, "enemies", enemies);
    m_CS->SetSRV(ctx, "enemyStates", enemyStates);
    m_CS->SetSRV(ctx, "enemyExtra", enemyExtra);   // 潜っている砂潜りは狙わない
    m_CS->SetUAV(ctx, "beamTargets", m_UAV.Get());
    m_CS->BindUAVs(ctx);
    ctx->Dispatch(Swarm::kMaxBeams, 1, 1);
    m_CS->UnbindSRVs(ctx);
    m_CS->UnbindUAVs(ctx);

    m_Staging.Copy(ctx, m_Buffer.Get());
}

void SwarmBeamTargets::ReadBack(ID3D11DeviceContext* ctx)
{
    // 読んだ 1 枚は未写しに戻す（同じ答えを 2 度読まない。光線が止まった後に古い物が残らない）
    m_Staging.TryRead(ctx, [&](const void* data, bool) { memcpy(m_Targets, data, sizeof(m_Targets)); }, true);
}
