// ============================================================
// SwarmOrbLooks.cpp
// 経験値オーブの本描画（自発光の宝石）と、吸い寄せ中の尾の粒子
// ============================================================
#include "Swarm/SwarmOrbLooks.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Renderer/Renderer.h"   // MVPBuffer
#include "Graphics/Light/LightTypes.h"
#include "Graphics/Model/Model.h"
#include "Graphics/Mesh/Mesh.h"
#include "Graphics/Material/Material.h"
#include "Graphics/PrimitiveBuilder.h"
#include "Particle/GPUParticleSystem.h"

namespace
{
    // SwarmOrbVS の b4（look の動きの分）
    struct OrbLookCB
    {
        float time, scale, bobHeight, bobSpeed;
        float spinSpeed, pulseAmount, pulseSpeed, fullPullSpeed;
        float stretchPerSpeed, stretchMax, tiltMax, pullGlow;
        DirectX::SimpleMath::Vector4 idleColor;
        DirectX::SimpleMath::Vector4 pullColor;
    };
    static_assert(sizeof(OrbLookCB) == 80, "OrbLookCB layout mismatch");
    // SwarmOrbPS の b1（b0 は LightBuffer）
    struct OrbShadeCB
    {
        float emissive, facet, rimGain, rimPower;
        float glintGain, glintPower, _pad[2];
        DirectX::SimpleMath::Vector4 rimColor;
    };
    static_assert(sizeof(OrbShadeCB) == 48, "OrbShadeCB layout mismatch");
    // SwarmOrbEmitCS の b3
    struct OrbEmitCB
    {
        uint32_t vfx;
        float    minSpeed;
        uint32_t _pad[2];
    };
    static_assert(sizeof(OrbEmitCB) == 16, "OrbEmitCB layout mismatch");
}

void SwarmOrbLooks::Initialize(ID3D11Device* device)
{
    m_VS = std::make_shared<VertexShader>();
    HRESULT hr = ShaderPath::Load(m_VS.get(), device, L"Shader/Swarm/SwarmOrbVS.hlsl");
    std::cout << "[SwarmSystem] OrbVS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    if (FAILED(hr)) m_VS.reset();

    m_PS = std::make_shared<PixelShader>();
    hr = ShaderPath::Load(m_PS.get(), device, L"Shader/Swarm/SwarmOrbPS.hlsl");
    std::cout << "[SwarmSystem] OrbPS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    if (FAILED(hr)) m_PS.reset();

    if (m_VS && m_PS)
    {
        m_Material = std::make_shared<Material>();
        m_Material->SetVertexShader(m_VS);
        m_Material->SetPixelShader(m_PS);
        // 見た目だけの大きさ（判定は OrbCB.pickupRadius で別）。
        // 四角の双角錐：横から見ると菱形、自転で面が光ったり陰ったりする。色は VS が look から入れる
        m_Model = PrimitiveBuilder::CreateBipyramid(device, 0.13f, 0.17f, 0.23f, 4);
    }

    // 無くてもオーブの尾が出ないだけ
    auto cs = std::make_shared<ComputeShader>();
    hr = ShaderPath::Load(cs.get(), device, L"Shader/Swarm/SwarmOrbEmitCS.hlsl");
    std::cout << "[SwarmSystem] OrbEmitCS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    m_EmitCS = SUCCEEDED(hr) ? cs : nullptr;
}

void SwarmOrbLooks::DispatchTrail(ID3D11DeviceContext* ctx, const EmitInputs& in)
{
    if (!m_EmitCS || !look.trail || m_TrailVfx == 0 || !in.particles) return;
    OrbEmitCB ecb = { m_TrailVfx, look.trailMinSpeed, {} };
    m_EmitCS->WriteBuffer(ctx, 0, in.global);
    m_EmitCS->WriteBuffer(ctx, 2, in.frame);
    m_EmitCS->WriteBuffer(ctx, 3, &ecb);
    m_EmitCS->Bind(ctx);
    m_EmitCS->SetSRV(ctx, "orbs", in.orbs);
    m_EmitCS->SetSRV(ctx, "orbStates", in.orbStates);
    m_EmitCS->SetSRV(ctx, "recipes", in.recipes);
    m_EmitCS->SetSRV(ctx, "emitters", in.emitters);
    m_EmitCS->SetSRV(ctx, "deadCount", in.particles->GetDeadCountSRV());
    m_EmitCS->SetUAV(ctx, "particles", in.particles->GetParticleUAV());
    m_EmitCS->SetUAV(ctx, "deadList", in.particles->GetDeadListUAV(), (UINT)-1);
    m_EmitCS->SetUAV(ctx, "emitBudget", in.emitBudget);
    m_EmitCS->BindUAVs(ctx);

    ctx->Dispatch((Swarm::kMaxOrbs + 255) / 256, 1, 1);

    m_EmitCS->UnbindSRVs(ctx);
    m_EmitCS->UnbindUAVs(ctx);
}

void SwarmOrbLooks::Render(ID3D11DeviceContext* ctx, MVPBuffer& cb, LightBuffer& light, ID3D11SamplerState* samp,
    float clock, ID3D11ShaderResourceView* orbs, ID3D11ShaderResourceView* orbStates)
{
    if (!m_Material || !m_Model) return;
    m_Material->Bind(ctx);
    ctx->PSSetSamplers(0, 1, &samp);
    m_VS->WriteBuffer(ctx, 0, &cb);   // 雑魚と同じ row_major View/Proj

    const Style& ol = look;
    OrbLookCB lookCB = {
        clock, ol.scale, ol.bobHeight, ol.bobSpeed,
        ol.spinSpeed, ol.pulseAmount, ol.pulseSpeed, ol.fullPullSpeed,
        ol.stretchPerSpeed, ol.stretchMax, ol.tiltMax, ol.pullGlow,
        ol.idleColor, ol.pullColor };
    m_VS->WriteBuffer(ctx, 4, &lookCB);

    // PS b0: 太陽の向き・カメラ・霧（雑魚と同じ光）、b1: 光り方
    OrbShadeCB shade = {
        ol.emissive, ol.facet, ol.rimGain, ol.rimPower,
        ol.glintGain, ol.glintPower, { 0.0f, 0.0f },
        ol.rimColor };
    m_PS->WriteBuffer(ctx, 0, &light);
    m_PS->WriteBuffer(ctx, 1, &shade);

    m_VS->SetSRV(ctx, "orbs", orbs);
    m_VS->SetSRV(ctx, "orbStates", orbStates);

    for (const auto& sub : m_Model->GetSubMeshes())
    {
        if (sub.mesh)
            sub.mesh->DrawInstanced(ctx, Swarm::kMaxOrbs);
    }

    m_VS->UnbindSRVs(ctx);
}
