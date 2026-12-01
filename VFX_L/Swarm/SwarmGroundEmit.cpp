// ============================================================
// SwarmGroundEmit.cpp
// 燃えている草・陽炎・舞う砂（GrassFireEmitCS）と砂旋の足元の砂埃（SwarmTornadoEmitCS）の発射
// ============================================================
#include "Swarm/SwarmGroundEmit.h"
#include "Swarm/SwarmCoreTypes.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Particle/GPUParticleSystem.h"

namespace
{
    std::shared_ptr<ComputeShader> LoadCS(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<ComputeShader>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmSystem] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }

    bool Usable(const GroundEmitInput* in)
    {
        return in != nullptr && in->stateMap && in->ground && in->height && in->vfx != 0;
    }
}

void SwarmGroundEmit::Initialize(ID3D11Device* device)
{
    m_FireEmitCS = LoadCS(device, L"Shader/Grass/GrassFireEmitCS.hlsl", "GrassFireEmitCS");
    m_TornadoEmitCS = LoadCS(device, L"Shader/Swarm/SwarmTornadoEmitCS.hlsl", "TornadoEmitCS");
}

void SwarmGroundEmit::SetGrassFire(const GroundEmitInput* in)
{
    m_HasGrassFire = Usable(in);
    if (m_HasGrassFire) m_GrassFire = *in;
}

void SwarmGroundEmit::SetSandHaze(const GroundEmitInput* in)
{
    m_HasSandHaze = Usable(in);
    if (m_HasSandHaze) m_SandHaze = *in;
}

void SwarmGroundEmit::SetSandDust(const GroundEmitInput* in)
{
    m_HasSandDust = Usable(in);
    if (m_HasSandDust) m_SandDust = *in;
}

void SwarmGroundEmit::Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt, float totalTime)
{
    // 草の火・砂の陽炎・風に舞う砂は同じ CS を入力を替えて回す（種はそれぞれずらす）
    if (m_HasGrassFire) DispatchGround(ctx, in, m_GrassFire, dt, totalTime, 0x7f4a7c15u);
    if (m_HasSandHaze) DispatchGround(ctx, in, m_SandHaze, dt, totalTime, 0x2c1b3c6du);
    if (m_HasSandDust) DispatchGround(ctx, in, m_SandDust, dt, totalTime, 0x5be1d3a7u);
    DispatchTornadoDust(ctx, in, dt, totalTime);
}

void SwarmGroundEmit::DispatchGround(ID3D11DeviceContext* ctx, const DispatchInputs& in, const GroundEmitInput& g,
    float dt, float totalTime, uint32_t seedXor)
{
    if (!m_FireEmitCS || !in.particles) return;
    if (!in.recipes || !in.emitters) return;

    // b0 = GlobalCB（ParticleCommon）。弾の分とは別の seed
    GlobalCB gcb = {};
    gcb.deltaTime = dt;
    gcb.totalTime = totalTime;
    gcb.baseSeed = (uint32_t)(totalTime * 1000.0f) ^ seedXor;
    gcb.emitterCount = 0;

    // GrassFireEmitCS の b2 と同じ並び（64B）
    struct FireEmitCB
    {
        DirectX::SimpleMath::Vector2 mapOrigin, mapSize;
        DirectX::SimpleMath::Vector3 camPos; float emitRadius;
        float ignite, rateMul; uint32_t vfx; float heightOffset;
        uint32_t channel; float pad[3];
    } fcb = {};
    static_assert(sizeof(FireEmitCB) == 64, "FireEmitCB: HLSL 側と不一致");
    fcb.mapOrigin = g.mapOrigin;
    fcb.mapSize = g.mapSize;
    fcb.camPos = g.camPos;
    fcb.emitRadius = g.emitRadius;
    fcb.ignite = g.ignite;
    fcb.rateMul = g.rateMul;
    fcb.vfx = g.vfx;
    fcb.heightOffset = g.heightOffset;
    fcb.channel = g.channel;

    m_FireEmitCS->WriteBuffer(ctx, 0, &gcb);
    m_FireEmitCS->WriteBuffer(ctx, 2, &fcb);
    m_FireEmitCS->Bind(ctx);
    m_FireEmitCS->SetSRV(ctx, "fireMap", g.stateMap);
    m_FireEmitCS->SetSRV(ctx, "groundMap", g.ground);
    m_FireEmitCS->SetSRV(ctx, "recipes", in.recipes);
    m_FireEmitCS->SetSRV(ctx, "emitters", in.emitters);
    m_FireEmitCS->SetSRV(ctx, "deadCount", in.particles->GetDeadCountSRV());
    m_FireEmitCS->SetSRV(ctx, "heightMap", g.height);
    m_FireEmitCS->SetUAV(ctx, "particles", in.particles->GetParticleUAV());
    m_FireEmitCS->SetUAV(ctx, "deadList", in.particles->GetDeadListUAV(), (UINT)-1);
    m_FireEmitCS->SetUAV(ctx, "emitBudget", in.emitBudget);
    m_FireEmitCS->BindUAVs(ctx);

    // 状態テクスチャの辺（GrassFireField::kSize など）。8x8 のグループ
    const UINT groups = (g.stateMapSize + 7) / 8;
    ctx->Dispatch(groups, groups, 1);

    m_FireEmitCS->UnbindSRVs(ctx);
    m_FireEmitCS->UnbindUAVs(ctx);
}

void SwarmGroundEmit::DispatchTornadoDust(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt, float totalTime)
{
    if (!m_TornadoEmitCS || !in.particles || m_TornadoDustVfx == 0 || !tornadoDust.enabled) return;
    if (!in.recipes || !in.emitters) return;

    GlobalCB gcb = {};
    gcb.deltaTime = dt;
    gcb.totalTime = totalTime;
    gcb.baseSeed = (uint32_t)(totalTime * 1000.0f) ^ 0x3c6ef372u;   // 他の発射と同じ乱数にならないように
    gcb.emitterCount = 0;

    // SwarmTornadoEmitCS の b2 と同じ並び（32B）
    struct TornadoEmitCB
    {
        float footY, rateMul; uint32_t vfx; float swirl;
        float footRadius; uint32_t slotCount; float pad[2];
    } tcb;
    static_assert(sizeof(TornadoEmitCB) == 32, "TornadoEmitCB: HLSL 側と不一致");
    tcb.footY = in.footY;
    tcb.rateMul = tornadoDust.rate;
    tcb.vfx = m_TornadoDustVfx;
    tcb.swirl = tornadoDust.swirl;
    tcb.footRadius = in.footRadius;
    tcb.slotCount = Swarm::kMaxEnemies;
    tcb.pad[0] = tcb.pad[1] = 0.0f;

    m_TornadoEmitCS->WriteBuffer(ctx, 0, &gcb);
    m_TornadoEmitCS->WriteBuffer(ctx, 2, &tcb);
    m_TornadoEmitCS->Bind(ctx);
    m_TornadoEmitCS->SetSRV(ctx, "enemies", in.enemies);
    m_TornadoEmitCS->SetSRV(ctx, "enemyStates", in.enemyStates);
    m_TornadoEmitCS->SetSRV(ctx, "enemyExtra", in.enemyExtra);
    m_TornadoEmitCS->SetSRV(ctx, "recipes", in.recipes);
    m_TornadoEmitCS->SetSRV(ctx, "emitters", in.emitters);
    m_TornadoEmitCS->SetSRV(ctx, "deadCount", in.particles->GetDeadCountSRV());
    m_TornadoEmitCS->SetUAV(ctx, "particles", in.particles->GetParticleUAV());
    m_TornadoEmitCS->SetUAV(ctx, "deadList", in.particles->GetDeadListUAV(), (UINT)-1);
    m_TornadoEmitCS->SetUAV(ctx, "emitBudget", in.emitBudget);
    m_TornadoEmitCS->BindUAVs(ctx);
    ctx->Dispatch((Swarm::kMaxEnemies + 255) / 256, 1, 1);
    m_TornadoEmitCS->UnbindSRVs(ctx);
    m_TornadoEmitCS->UnbindUAVs(ctx);
}
