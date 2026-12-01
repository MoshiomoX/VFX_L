// ============================================================
// SwarmWindSources.cpp
// 局所の風源の表を毎フレーム作り直す（SwarmWindSourceCS）。
// 表と枠取りの数を 0 に戻してから、CPU の風源を上げ、生きている砂旋 1 本 = 1 つ、引き寄せの範囲（渦）1 つ = 1 つを書く。
// 読む側（GrassVS / DebrisUpdateCS / ParticleUpdateCS）は radius 0 の枠を飛ばす。
// 出来た表は StagingRing で 3 枚輪転して CPU へ写す（待たない。読めなければ前の値のまま）
// ============================================================
#include "Swarm/SwarmWindSources.h"
#include "Swarm/SwarmCoreTypes.h"
#include "Swarm/SwarmAreaTypes.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"

using Microsoft::WRL::ComPtr;

bool SwarmWindSources::Initialize(ID3D11Device* device)
{
    // 表（UAV + SRV）
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(Swarm::WindSource) * Swarm::kMaxWindSources;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = sizeof(Swarm::WindSource);
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_SourceBuffer)))
        {
            std::cout << "[Error] SwarmSystem: windSources buffer failed" << std::endl;
            return false;
        }
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_UNKNOWN;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = Swarm::kMaxWindSources;
        if (FAILED(device->CreateUnorderedAccessView(m_SourceBuffer.Get(), &ud, &m_SourceUAV)))
        {
            std::cout << "[Error] SwarmSystem: windSources UAV failed" << std::endl;
            return false;
        }
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_UNKNOWN;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sd.Buffer.NumElements = Swarm::kMaxWindSources;
        if (FAILED(device->CreateShaderResourceView(m_SourceBuffer.Get(), &sd, &m_SourceSRV)))
        {
            std::cout << "[Error] SwarmSystem: windSources SRV failed" << std::endl;
            return false;
        }
    }
    // 枠取りの数（RAW 16B）
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 16;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_Count)))
        {
            std::cout << "[Error] SwarmSystem: windSourceCount raw buffer failed" << std::endl;
            return false;
        }
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_R32_TYPELESS;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        ud.Buffer.NumElements = 4;
        if (FAILED(device->CreateUnorderedAccessView(m_Count.Get(), &ud, &m_CountUAV)))
        {
            std::cout << "[Error] SwarmSystem: windSourceCount raw UAV failed" << std::endl;
            return false;
        }
    }
    // CPU のマント・転がり草が読む写し
    if (!m_Staging.Create(device, sizeof(Swarm::WindSource) * Swarm::kMaxWindSources)) return false;
    m_Local = {};
    // CPU の風源：毎フレーム Map で書く DYNAMIC の structured buffer
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(Swarm::WindSource) * Swarm::kMaxWindSources;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = sizeof(Swarm::WindSource);
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_CpuBuffer))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_UNKNOWN;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sd.Buffer.NumElements = Swarm::kMaxWindSources;
        if (FAILED(device->CreateShaderResourceView(m_CpuBuffer.Get(), &sd, &m_CpuSRV))) return false;
    }
    // 無くても風源が空のまま
    auto cs = std::make_shared<ComputeShader>();
    const HRESULT hr = ShaderPath::Load(cs.get(), device, L"Shader/Swarm/SwarmWindSourceCS.hlsl");
    std::cout << "[SwarmSystem] WindSourceCS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    m_CS = SUCCEEDED(hr) ? cs : nullptr;
    return true;
}

// CPU の風源（突風）の歳を進め、生きている物と今フレームだけの物を表の形にして上げる
uint32_t SwarmWindSources::UploadCpuSources(ID3D11DeviceContext* ctx, float dt)
{
    if (!m_CpuBuffer) return 0;
    uint32_t count = 0;
    Swarm::WindSource cpu[Swarm::kMaxWindSources] = {};
    for (size_t i = 0; i < m_Bursts.size();)
    {
        Burst& b = m_Bursts[i];
        b.age += dt;
        if (b.age >= b.life) { m_Bursts.erase(m_Bursts.begin() + i); continue; }
        if (count < Swarm::kMaxWindSources)
        {
            Swarm::WindSource& w = cpu[count++];
            w.pos[0] = b.pos.x; w.pos[1] = b.pos.y; w.pos[2] = b.pos.z;
            w.radius = b.radius;
            w.swirl = b.swirl; w.updraft = b.updraft; w.inflow = b.inflow;
            w.fade = std::sin(DirectX::XM_PI * (b.age / b.life));   // 0 から強まり、寿命の半分で最大、終わりで 0
            w.pushDir[0] = b.dir.x; w.pushDir[1] = b.dir.y;
            w.push = b.push;
            w.self = b.self ? 1.0f : 0.0f;
        }
        ++i;
    }
    for (const Swarm::WindSource& w : m_FrameSources)
        if (count < Swarm::kMaxWindSources) cpu[count++] = w;
    m_FrameSources.clear();
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(ctx->Map(m_CpuBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return 0;
    memcpy(mapped.pData, cpu, sizeof(cpu));
    ctx->Unmap(m_CpuBuffer.Get(), 0);
    return count;
}

void SwarmWindSources::Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt)
{
    if (m_SourceUAV && m_CountUAV)
    {
        const UINT zeros[4] = { 0, 0, 0, 0 };
        ctx->ClearUnorderedAccessViewUint(m_SourceUAV.Get(), zeros);
        ctx->ClearUnorderedAccessViewUint(m_CountUAV.Get(), zeros);
        const uint32_t cpuCount = m_CS ? UploadCpuSources(ctx, dt) : 0;
        if (m_CS && (cpuCount > 0 || tornado.enabled || vortex.enabled))
        {
            // SwarmWindSourceCS の b0 と同じ並び（80B）
            struct WindSourceCB
            {
                float footY, radiusMul, hitRadius, swirl;
                float updraft, inflow, growTime; uint32_t slotCount;
                uint32_t cpuCount, tornadoOn, vortexOn, areaCount;
                float vRadiusMul, vSwirl, vUpdraft, vInflow;   // 引き寄せの範囲（渦）
                float vGroundY, vFadeTime, pad[2];
            } cb = {};
            static_assert(sizeof(WindSourceCB) == 80, "WindSourceCB: HLSL 側と不一致");
            cb.footY = in.footY;
            cb.radiusMul = tornado.radiusMul;
            cb.hitRadius = in.hitRadius;
            cb.swirl = tornado.swirl;
            cb.updraft = tornado.updraft;
            cb.inflow = tornado.inflow;
            cb.growTime = tornado.growTime;
            cb.slotCount = Swarm::kMaxEnemies;
            cb.cpuCount = cpuCount;
            cb.tornadoOn = tornado.enabled ? 1u : 0u;
            cb.vortexOn = vortex.enabled ? 1u : 0u;
            cb.areaCount = Swarm::kMaxAreas;
            cb.vRadiusMul = vortex.radiusMul;
            cb.vSwirl = vortex.swirl;
            cb.vUpdraft = vortex.updraft;
            cb.vInflow = vortex.inflow;
            cb.vGroundY = vortex.groundY;
            cb.vFadeTime = vortex.fadeTime;

            m_CS->WriteBuffer(ctx, 0, &cb);
            m_CS->Bind(ctx);
            m_CS->SetSRV(ctx, "enemies", in.enemies);
            m_CS->SetSRV(ctx, "enemyStates", in.enemyStates);
            m_CS->SetSRV(ctx, "enemyExtra", in.enemyExtra);
            m_CS->SetSRV(ctx, "cpuSources", m_CpuSRV.Get());
            m_CS->SetSRV(ctx, "areas", in.areas);
            m_CS->SetSRV(ctx, "areaStates", in.areaStates);
            m_CS->SetUAV(ctx, "windSources", m_SourceUAV.Get());
            m_CS->SetUAV(ctx, "windCount", m_CountUAV.Get());
            m_CS->BindUAVs(ctx);
            ctx->Dispatch((Swarm::kMaxEnemies + 255) / 256, 1, 1);
            m_CS->UnbindSRVs(ctx);
            m_CS->UnbindUAVs(ctx);
        }
    }
    // 出来た表を CPU へ写す（読むのは 2〜3 フレーム後）
    m_Staging.Copy(ctx, m_SourceBuffer.Get());
}

void SwarmWindSources::ReadBack(ID3D11DeviceContext* ctx)
{
    m_Staging.TryRead(ctx, [&](const void* data, bool)
        { memcpy(m_Local.sources.data(), data, sizeof(Swarm::WindSource) * Swarm::kMaxWindSources); });
}
