// ============================================================
// SwarmEnemyOverlay.cpp
// 雑魚の頭上の HP バーと足元の丸い影。説明は SwarmEnemyOverlay.h
// ============================================================
#include "Swarm/SwarmEnemyOverlay.h"
#include "Swarm/SwarmDrawInputs.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Renderer/RenderStates.h"

namespace
{
    template <class T>
    std::shared_ptr<T> LoadShader(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<T>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmEnemyOverlay] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }
}

bool SwarmEnemyOverlay::Initialize(ID3D11Device* device, ID3D11DeviceContext* context)
{
    m_Context = context;
    // 失敗してもバー / 影が出ないだけ
    m_HpBarVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmEnemyHpBarVS.hlsl", "EnemyHpBarVS");
    m_HpBarPS = LoadShader<PixelShader>(device, L"Shader/Swarm/SwarmEnemyHpBarPS.hlsl", "EnemyHpBarPS");
    m_BlobShadowVS = LoadShader<VertexShader>(device, L"Shader/Swarm/SwarmBlobShadowVS.hlsl", "BlobShadowVS");
    m_BlobShadowPS = LoadShader<PixelShader>(device, L"Shader/Swarm/SwarmBlobShadowPS.hlsl", "BlobShadowPS");

    const uint32_t init[4] = { 6, 0, 0, 0 };
    m_Args = Swarm::CreateDrawArgs(device, init, 4);
    return m_Args != nullptr;
}

void SwarmEnemyOverlay::CopyCounts(const SwarmDrawInputs& in)
{
    Swarm::CopyInstanceCount(in.context, m_Args.Get(), in.aliveListUAV);
}

void SwarmEnemyOverlay::BeginPass()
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
// 足元の丸い影
// 四隅を高さ場に載せる（b1 の格子、b2 の centerAboveFeet、t3 の高さ場）。
// premultiplied の AlphaBlend（黒 x a = 地面を a だけ暗くする）
// ============================================================
void SwarmEnemyOverlay::RenderBlobShadows(const SwarmDrawInputs& in)
{
    if (!blobShadow.enabled || !m_BlobShadowVS || !m_BlobShadowPS || !m_Args || !in.heights) return;

    BlobShadowCB cb = {};
    cb.view = in.view;
    cb.proj = in.proj;
    cb.radius = blobShadow.radius;
    cb.strength = blobShadow.strength;
    cb.lift = blobShadow.lift;
    cb.softness = blobShadow.softness;
    cb.clamp = blobShadow.clamp;
    m_BlobShadowVS->WriteBuffer(m_Context, 0, &cb);
    m_BlobShadowPS->WriteBuffer(m_Context, 0, &cb);
    m_BlobShadowVS->WriteBuffer(m_Context, 1, in.frame);
    m_BlobShadowVS->WriteBuffer(m_Context, 2, in.ai);
    m_BlobShadowVS->WriteBuffer(m_Context, 4, in.kind);   // 氷の上で持ち上げる（g_IceOn）
    if (in.iceMap && in.pondTop)
    {
        m_BlobShadowVS->SetSRV(m_Context, "g_IceMap", in.iceMap);
        m_BlobShadowVS->SetSRV(m_Context, "g_PondTop", in.pondTop);
    }

    m_BlobShadowVS->SetSRV(m_Context, "enemies", in.enemies);
    m_BlobShadowVS->SetSRV(m_Context, "enemyStates", in.enemyStates);
    m_BlobShadowVS->SetSRV(m_Context, "aliveList", in.aliveList);
    m_BlobShadowVS->SetSRV(m_Context, "heights", in.heights);
    m_BlobShadowVS->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    m_BlobShadowVS->Bind(m_Context);
    m_BlobShadowPS->Bind(m_Context);
    BeginPass();

    m_Context->DrawInstancedIndirect(m_Args.Get(), 0);

    // 次のフレームの Compute が UAV として使うので外す
    m_BlobShadowVS->UnbindSRVs(m_Context);
    RenderStates::Get().Restore(m_Context);
}

// ============================================================
// 頭上の HP バー
// 手前の雑魚や壁に隠れるが、バー同士は上書きし合わない（深度は読むだけ）。
// 減った部分の背景が半透明なので AlphaBlend
// ============================================================
void SwarmEnemyOverlay::RenderHpBars(const SwarmDrawInputs& in)
{
    if (!hpBar.enabled || !m_HpBarVS || !m_HpBarPS || !m_Args || !in.enemyMaxHp) return;

    HpBarCB cb;
    cb.view = in.view;
    cb.proj = in.proj;
    cb.width = hpBar.width;
    cb.height = hpBar.height;
    cb.offset = hpBar.offset;
    cb.border = hpBar.border;
    cb.fill = hpBar.fill;
    cb.back = hpBar.back;
    cb.edge = hpBar.edge;
    m_HpBarVS->WriteBuffer(m_Context, 0, &cb);
    m_HpBarVS->WriteBuffer(m_Context, 2, in.ai);      // 足元の高さ（半径・カプセル）
    if (in.iceMap && in.pondTop)
    {
        m_HpBarVS->SetSRV(m_Context, "g_IceMap", in.iceMap);
        m_HpBarVS->SetSRV(m_Context, "g_PondTop", in.pondTop);
    }
    m_HpBarVS->WriteBuffer(m_Context, 4, in.kind);    // エリートの体格
    m_HpBarPS->WriteBuffer(m_Context, 0, &cb);

    m_HpBarVS->SetSRV(m_Context, "enemies", in.enemies);
    m_HpBarVS->SetSRV(m_Context, "enemyStates", in.enemyStates);
    m_HpBarVS->SetSRV(m_Context, "aliveList", in.aliveList);
    m_HpBarVS->SetSRV(m_Context, "enemyMaxHp", in.enemyMaxHp);
    m_HpBarVS->SetSRV(m_Context, "enemyExtra", in.enemyExtra);

    m_HpBarVS->Bind(m_Context);
    m_HpBarPS->Bind(m_Context);
    BeginPass();

    m_Context->DrawInstancedIndirect(m_Args.Get(), 0);

    m_HpBarVS->UnbindSRVs(m_Context);
    RenderStates::Get().Restore(m_Context);
}
