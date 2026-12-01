// ============================================================
// SwarmListLooks.cpp
// 描画リスト毎の皮と飾り。
// 飾りの頂点は焼いた雑魚の網と同じ空間なので、体と同じ SwarmEnemyVS・同じ定数で描けば部品と一緒に動く
// （g_AnimPart = くっつける部品）。体の周りを回る飾りは g_AnimMode = 1、ガーゴイルの翼は 2（VS が回す）。
// 砕け散りの時は SwarmCorpseVS で、飾りも部品と一緒に飛ぶ（動く飾りは 1 つずつ別の破片）。
// ============================================================
#include "Swarm/SwarmListLooks.h"
#include "Graphics/Model/Model.h"
#include "Graphics/Mesh/Mesh.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Material/Texture.h"

namespace
{
    // 飾り毎・submesh 毎の間接引数（IndexCountPerInstance, InstanceCount, StartIndex, BaseVertex, StartInstance）
    std::vector<std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>>> MakeDecoArgs(
        ID3D11Device* device, const std::vector<Swarm::BossDecoration>& decos)
    {
        std::vector<std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>>> out;
        for (const Swarm::BossDecoration& d : decos)
        {
            std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>> list;
            if (d.model)
                for (const auto& sub : d.model->GetSubMeshes())
                {
                    Microsoft::WRL::ComPtr<ID3D11Buffer> args;
                    if (sub.mesh)
                    {
                        D3D11_BUFFER_DESC desc = {};
                        desc.ByteWidth = sizeof(uint32_t) * 5;
                        desc.Usage = D3D11_USAGE_DEFAULT;
                        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
                        desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
                        const uint32_t init[5] = { sub.mesh->GetIndexCount(), 0, 0, 0, 0 };
                        D3D11_SUBRESOURCE_DATA sd = {};
                        sd.pSysMem = init;
                        if (FAILED(device->CreateBuffer(&desc, &sd, &args))) args.Reset();
                    }
                    list.push_back(args);
                }
            out.push_back(std::move(list));
        }
        return out;
    }
}

void SwarmListLooks::Set(uint32_t list, std::shared_ptr<Texture> albedo, std::vector<Swarm::BossDecoration> decorations, bool hideBody)
{
    if (list >= Swarm::kEnemyKinds) return;
    m_Albedo[list] = std::move(albedo);
    m_Decos[list] = std::move(decorations);
    m_HideBody[list] = hideBody;
    m_Args[list].clear();
    m_CorpseArgs[list].clear();
    if (!m_Device) return;
    if (!m_White)
    {
        m_White = std::make_shared<Texture>();
        m_White->CreateSolid(m_Device, 255, 255, 255, 255);
    }
    m_Args[list] = MakeDecoArgs(m_Device, m_Decos[list]);
    m_CorpseArgs[list] = MakeDecoArgs(m_Device, m_Decos[list]);
}

void SwarmListLooks::SetAlbedo(uint32_t list, std::shared_ptr<Texture> albedo)
{
    if (list < Swarm::kEnemyKinds) m_Albedo[list] = std::move(albedo);
}

Texture* SwarmListLooks::Albedo(uint32_t list) const
{
    return list < Swarm::kEnemyKinds ? m_Albedo[list].get() : nullptr;
}

void SwarmListLooks::CopyCounts(ID3D11DeviceContext* ctx, const Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> (&kindLists)[Swarm::kEnemyKinds])
{
    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
        for (auto& deco : m_Args[k])
            for (auto& args : deco)
                if (args) ctx->CopyStructureCount(args.Get(), sizeof(uint32_t) * 1, kindLists[k].Get());
}

void SwarmListLooks::CopyCorpseCounts(ID3D11DeviceContext* ctx, const Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> (&corpseLists)[Swarm::kEnemyKinds])
{
    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
        for (auto& deco : m_CorpseArgs[k])
            for (auto& args : deco)
                if (args) ctx->CopyStructureCount(args.Get(), sizeof(uint32_t) * 1, corpseLists[k].Get());
}

void SwarmListLooks::Render(ID3D11DeviceContext* ctx, uint32_t list, VertexShader& enemyVS, PixelShader& enemyPS, Swarm::EnemyAnimCB& anim)
{
    if (list >= Swarm::kEnemyKinds || m_Decos[list].empty() || !m_White) return;
    const auto& decos = m_Decos[list];
    const auto& argsList = m_Args[list];
    enemyPS.SetTexture(ctx, 0, m_White.get());
    for (size_t d = 0; d < decos.size() && d < argsList.size(); ++d)
    {
        const Swarm::BossDecoration& deco = decos[d];
        if (!deco.model) continue;
        const bool orbit = (deco.part == Swarm::kDecoOrbit);
        const bool flap = (deco.flap.w != 0.0f);
        anim.part = orbit ? 0u : deco.part;
        anim.mode = orbit ? 1u : (deco.floating ? 6u : (deco.insectLeg ? 5u : (deco.leg ? 4u : (deco.tail ? 3u : (flap ? 2u : 0u)))));   // 3 = 尾 / 首、4 = 四足の脚、5 = 虫の脚、6 = 浮く魔神の部品
        anim.orbitSpeed = deco.orbitSpeed;
        anim.flap[0] = deco.flap.x;
        anim.flap[1] = deco.flap.y;
        anim.flap[2] = deco.flap.z;
        anim.flap[3] = deco.flap.w;
        anim.hunch = deco.hunch;
        anim.hinge[0] = deco.hinge.x;
        anim.hinge[1] = deco.hinge.y;
        anim.hinge[2] = deco.hinge.z;
        anim.hinge[3] = deco.hinge.w;
        anim.hunchPivot[0] = deco.hunchPivot.x;
        anim.hunchPivot[1] = deco.hunchPivot.y;
        anim.hunchPivot[2] = deco.hunchPivot.z;
        enemyVS.WriteBuffer(ctx, 4, &anim);
        const auto& subs = deco.model->GetSubMeshes();
        for (size_t i = 0; i < subs.size() && i < argsList[d].size(); ++i)
            if (subs[i].mesh && argsList[d][i])
                subs[i].mesh->DrawIndexedInstancedIndirect(ctx, argsList[d][i].Get(), 0);
    }
    // 体の描画に使う値へ戻す
    anim.mode = 0u;
    anim.orbitSpeed = 0.0f;
    anim.flap[0] = anim.flap[1] = anim.flap[2] = anim.flap[3] = 0.0f;
    anim.hunch = 0.0f;
    anim.hinge[0] = anim.hinge[1] = anim.hinge[2] = anim.hinge[3] = 0.0f;
    anim.hunchPivot[0] = anim.hunchPivot[1] = anim.hunchPivot[2] = 0.0f;
}

// CorpseCB.part を飾りの部品にして描く = 兜は頭と一緒に、盾は腕と一緒に飛ぶ
void SwarmListLooks::RenderCorpse(ID3D11DeviceContext* ctx, uint32_t list, VertexShader& corpseVS, PixelShader& enemyPS, Swarm::CorpseCB& ccb)
{
    if (list >= Swarm::kEnemyKinds || m_Decos[list].empty() || !m_White) return;
    const auto& decos = m_Decos[list];
    const auto& argsList = m_CorpseArgs[list];
    enemyPS.SetTexture(ctx, 0, m_White.get());
    // 動く飾り（翼・脚・尾・首・回る物・腕）と、体を描かないリストの飾りは、1 つずつ別の破片として飛ばす。
    // 破片の支点 = 飾りのバウンディングボックスの中心（pivot[7] に入れる。部品の支点は 6 個なので 7 は空き）、
    // part = 8 + 番号（VS では乱数の種にだけ使う。支点は min(part, 7)）
    const DirectX::SimpleMath::Vector4 keepPivot7 = ccb.pivot[7];
    const bool splitAll = m_HideBody[list];
    for (size_t d = 0; d < decos.size() && d < argsList.size(); ++d)
    {
        const Swarm::BossDecoration& deco = decos[d];
        if (!deco.model) continue;
        const bool own = splitAll || deco.part == Swarm::kDecoOrbit || deco.flap.w != 0.0f || deco.tail || deco.leg || deco.insectLeg;
        if (own)
        {
            DirectX::SimpleMath::Vector3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
            for (const auto& sm : deco.model->GetSubMeshes())
            {
                lo = DirectX::SimpleMath::Vector3::Min(lo, sm.boundsMin);
                hi = DirectX::SimpleMath::Vector3::Max(hi, sm.boundsMax);
            }
            if (lo.x > hi.x) continue;
            const DirectX::SimpleMath::Vector3 c = (lo + hi) * 0.5f;
            ccb.pivot[7] = DirectX::SimpleMath::Vector4(c.x, c.y, c.z, 0.0f);
            ccb.part = 8u + (uint32_t)d;
        }
        else
        {
            ccb.pivot[7] = keepPivot7;
            ccb.part = deco.part;
        }
        corpseVS.WriteBuffer(ctx, 4, &ccb);
        const auto& subs = deco.model->GetSubMeshes();
        for (size_t i = 0; i < subs.size() && i < argsList[d].size(); ++i)
            if (subs[i].mesh && argsList[d][i])
                subs[i].mesh->DrawIndexedInstancedIndirect(ctx, argsList[d][i].Get(), 0);
    }
    ccb.pivot[7] = keepPivot7;
}
