// ============================================================
// SwarmCorpses.cpp
// 死んだ敵の砕け散り：生 → 死の追跡、砕け中の一覧、部品毎の間接描画
// ============================================================
#include "Swarm/SwarmCorpses.h"
#include "Swarm/SwarmListLooks.h"
#include "Swarm/SwarmEnemyDrawCBs.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Renderer/RenderStates.h"
#include "Graphics/Renderer/Renderer.h"   // MVPBuffer
#include "Graphics/Model/Model.h"
#include "Graphics/Material/Material.h"

using namespace DirectX::SimpleMath;
using Microsoft::WRL::ComPtr;

namespace
{
    // SwarmCorpseTrackCS の b4
    struct TrackCB { float time; uint32_t on; uint32_t deathArea; uint32_t _pad; };
    static_assert(sizeof(TrackCB) == 16, "TrackCB: SwarmCorpseTrackCS の SwarmCorpseTrackCB と不一致");
    // SwarmCorpseListCS / List2CS / List3CS の b4
    struct ListCB { float time; float life; float _pad[2]; };
    static_assert(sizeof(ListCB) == 16, "ListCB: SwarmCorpseListCB.hlsli と不一致");

    std::shared_ptr<ComputeShader> LoadCS(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<ComputeShader>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmSystem] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }

    void LogFail(const char* name, const char* what)
    {
        std::cout << "[Error] SwarmSystem: " << name << " " << what << " failed" << std::endl;
    }
}

bool SwarmCorpses::CreateBuffers(ID3D11Device* device, ID3D11DeviceContext* ctx)
{
    // ---- 前フレームの生死（R32_UINT、UAV + SRV）----
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(uint32_t) * Swarm::kMaxEnemies;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_PrevAliveBuffer))) { LogFail("prevAlive", "state buffer"); return false; }
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_R32_UINT;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = Swarm::kMaxEnemies;
        if (FAILED(device->CreateUnorderedAccessView(m_PrevAliveBuffer.Get(), &ud, &m_PrevAliveUAV))) { LogFail("prevAlive", "state UAV"); return false; }
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_R32_UINT;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sd.Buffer.NumElements = Swarm::kMaxEnemies;
        if (FAILED(device->CreateShaderResourceView(m_PrevAliveBuffer.Get(), &sd, &m_PrevAliveSRV))) { LogFail("prevAlive", "state SRV"); return false; }
    }
    // ---- 尸の環（構造化、UAV + SRV）----
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(Swarm::Corpse) * Swarm::kMaxCorpses;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = sizeof(Swarm::Corpse);
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_Buffer))) { LogFail("corpse", "buffer"); return false; }
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_UNKNOWN;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = Swarm::kMaxCorpses;
        if (FAILED(device->CreateUnorderedAccessView(m_Buffer.Get(), &ud, &m_UAV))) { LogFail("corpse", "UAV"); return false; }
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_UNKNOWN;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sd.Buffer.NumElements = Swarm::kMaxCorpses;
        if (FAILED(device->CreateShaderResourceView(m_Buffer.Get(), &sd, &m_SRV))) { LogFail("corpse", "SRV"); return false; }
    }
    // ---- 環の通し番号（RAW 16B、InterlockedAdd 用）----
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 16;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_Head))) { LogFail("corpseHead", "raw buffer"); return false; }
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_R32_TYPELESS;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        ud.Buffer.NumElements = 16 / 4;
        if (FAILED(device->CreateUnorderedAccessView(m_Head.Get(), &ud, &m_HeadUAV))) { LogFail("corpseHead", "raw UAV"); return false; }
    }

    // DEFAULT のバッファは初期内容が未定義なので 0 にする
    const UINT zero[4] = { 0, 0, 0, 0 };
    ctx->ClearUnorderedAccessViewUint(m_PrevAliveUAV.Get(), zero);   // 全員「前は死んでいた」
    ctx->ClearUnorderedAccessViewUint(m_UAV.Get(), zero);            // birth 0 = 空き
    ctx->ClearUnorderedAccessViewUint(m_HeadUAV.Get(), zero);
    return true;
}

void SwarmCorpses::LoadShaders(ID3D11Device* device)
{
    m_TrackCS = LoadCS(device, L"Shader/Swarm/SwarmCorpseTrackCS.hlsl", "CorpseTrackCS");
    m_ListCS = LoadCS(device, L"Shader/Swarm/SwarmCorpseListCS.hlsl", "CorpseListCS");
    m_List2CS = LoadCS(device, L"Shader/Swarm/SwarmCorpseList2CS.hlsl", "CorpseList2CS");
    m_List3CS = LoadCS(device, L"Shader/Swarm/SwarmCorpseList3CS.hlsl", "CorpseList3CS");

    // PS は雑魚と同じ物を使う
    m_VS = std::make_shared<VertexShader>();
    const HRESULT hr = ShaderPath::Load(m_VS.get(), device, L"Shader/Swarm/SwarmCorpseVS.hlsl");
    std::cout << "[SwarmSystem] CorpseVS: " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
    if (FAILED(hr)) m_VS.reset();
}

bool SwarmCorpses::CreateDrawLists(ID3D11Device* device, const Model& enemyModel)
{
    // 砕け中の環の番号の一覧（append。大きさは敵と同じで足りる）
    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(uint32_t) * Swarm::kMaxEnemies;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = sizeof(uint32_t);
        if (FAILED(device->CreateBuffer(&bd, nullptr, &m_ListBuffer[k]))) return false;

        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_UNKNOWN;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = Swarm::kMaxEnemies;
        ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_APPEND;
        if (FAILED(device->CreateUnorderedAccessView(m_ListBuffer[k].Get(), &ud, &m_ListUAV[k]))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_UNKNOWN;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sd.Buffer.NumElements = Swarm::kMaxEnemies;
        if (FAILED(device->CreateShaderResourceView(m_ListBuffer[k].Get(), &sd, &m_ListSRV[k]))) return false;
    }

    // submesh 毎の間接引数（IndexCount は submesh 固有、InstanceCount は一覧の長さを毎フレーム写す）
    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
    {
        auto& out = m_DrawArgs[k];
        out.clear();
        for (const auto& sub : enemyModel.GetSubMeshes())
        {
            if (!sub.mesh) { out.emplace_back(); continue; }

            D3D11_BUFFER_DESC desc = {};
            desc.ByteWidth = sizeof(uint32_t) * 5;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
            desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
            // IndexCountPerInstance, InstanceCount, StartIndex, BaseVertex, StartInstance
            const uint32_t init[5] = { sub.mesh->GetIndexCount(), 0, 0, 0, 0 };
            D3D11_SUBRESOURCE_DATA sd = {};
            sd.pSysMem = init;
            ComPtr<ID3D11Buffer> args;
            if (FAILED(device->CreateBuffer(&desc, &sd, &args))) return false;
            out.push_back(args);
        }
    }
    return true;
}

void SwarmCorpses::ClearDrawArgs()
{
    for (auto& args : m_DrawArgs) args.clear();
}

void SwarmCorpses::ClearPrevAlive(ID3D11DeviceContext* ctx)
{
    const UINT zero[4] = { 0, 0, 0, 0 };
    ctx->ClearUnorderedAccessViewUint(m_PrevAliveUAV.Get(), zero);
}

// ============================================================
// 1) 敵の槽 1 つに 1 スレッド：前フレームは生きていて今は死んでいる槽 = 死んだ。最後の位置・向き・種類を
//    尸の環へ書き、足元に土煙の範囲を出す（切っている間も「前の生死」だけは追う）
// 2) 環の枠 1 つに 1 スレッド：まだ砕けている物を見た目毎の一覧へ → 各 submesh の InstanceCount
// ============================================================
void SwarmCorpses::Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in)
{
    if (!m_TrackCS || !m_ListCS) return;

    TrackCB tcb = { in.clock, style.enabled ? 1u : 0u, style.deathArea, 0u };
    m_TrackCS->WriteBuffer(ctx, 0, in.frame);
    m_TrackCS->WriteBuffer(ctx, 4, &tcb);
    m_TrackCS->WriteBuffer(ctx, 5, in.kind);
    m_TrackCS->Bind(ctx);
    m_TrackCS->SetSRV(ctx, "enemies", in.enemies);
    m_TrackCS->SetSRV(ctx, "enemyStates", in.enemyStates);
    m_TrackCS->SetSRV(ctx, "enemyExtra", in.enemyExtra);
    m_TrackCS->SetSRV(ctx, "areaDefs", in.areaDefs);
    m_TrackCS->SetUAV(ctx, "prevAlive", m_PrevAliveUAV.Get());
    m_TrackCS->SetUAV(ctx, "corpses", m_UAV.Get());
    m_TrackCS->SetUAV(ctx, "corpseHead", m_HeadUAV.Get());
    m_TrackCS->SetUAV(ctx, "areas", in.areas);
    m_TrackCS->SetUAV(ctx, "areaStates", in.areaStates);
    m_TrackCS->SetUAV(ctx, "enemyEvents", in.enemyEvents);
    m_TrackCS->BindUAVs(ctx);
    ctx->Dispatch((Swarm::kMaxEnemies + 255) / 256, 1, 1);
    m_TrackCS->UnbindSRVs(ctx);
    m_TrackCS->UnbindUAVs(ctx);

    if (m_DrawArgs[0].empty()) return;   // 敵の網がまだ無い
    ListCB lcb = { in.clock, style.life, { 0.0f, 0.0f } };
    DispatchLists(ctx, &lcb);

    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
        for (auto& args : m_DrawArgs[k])
            if (args) ctx->CopyStructureCount(args.Get(), sizeof(uint32_t) * 1, m_ListUAV[k].Get());
    if (in.looks) in.looks->CopyCorpseCounts(ctx, m_ListUAV);
}

// 見た目毎の一覧。1 本の CS の UAV は 8 本までなので 3 本に分ける（CB は同じ物）
void SwarmCorpses::DispatchLists(ID3D11DeviceContext* ctx, void* listCB)
{
    m_ListCS->WriteBuffer(ctx, 4, listCB);
    m_ListCS->Bind(ctx);
    m_ListCS->SetSRV(ctx, "corpses", m_SRV.Get());
    m_ListCS->SetUAV(ctx, "mobCorpses", m_ListUAV[Swarm::kDrawListMob].Get(), 0);
    m_ListCS->SetUAV(ctx, "bomberCorpses", m_ListUAV[Swarm::kDrawListBomber].Get(), 0);
    m_ListCS->SetUAV(ctx, "ghostCorpses", m_ListUAV[Swarm::kDrawListGhost].Get(), 0);
    m_ListCS->SetUAV(ctx, "splitterCorpses", m_ListUAV[Swarm::kDrawListSplitter].Get(), 0);
    m_ListCS->SetUAV(ctx, "bruteCorpses", m_ListUAV[Swarm::kDrawListBrute].Get(), 0);
    m_ListCS->SetUAV(ctx, "chargerCorpses", m_ListUAV[Swarm::kDrawListCharger].Get(), 0);
    m_ListCS->SetUAV(ctx, "shieldCorpses", m_ListUAV[Swarm::kDrawListShield].Get(), 0);
    m_ListCS->SetUAV(ctx, "burrowerCorpses", m_ListUAV[Swarm::kDrawListBurrower].Get(), 0);
    m_ListCS->BindUAVs(ctx);
    ctx->Dispatch((Swarm::kMaxCorpses + 63) / 64, 1, 1);
    m_ListCS->UnbindSRVs(ctx);
    m_ListCS->UnbindUAVs(ctx);

    // Boss・砂嵐の術師・突撃爆弾兵・遺跡の敵（自分の皮で砕ける）
    if (m_List2CS)
    {
        m_List2CS->WriteBuffer(ctx, 4, listCB);
        m_List2CS->Bind(ctx);
        m_List2CS->SetSRV(ctx, "corpses", m_SRV.Get());
        m_List2CS->SetUAV(ctx, "bossCorpses", m_ListUAV[Swarm::kDrawListBoss].Get(), 0);
        m_List2CS->SetUAV(ctx, "sandMageCorpses", m_ListUAV[Swarm::kDrawListSandMage].Get(), 0);
        m_List2CS->SetUAV(ctx, "dashBomberCorpses", m_ListUAV[Swarm::kDrawListDashBomber].Get(), 0);
        m_List2CS->SetUAV(ctx, "armorCorpses", m_ListUAV[Swarm::kDrawListArmor].Get(), 0);
        m_List2CS->SetUAV(ctx, "gargoyleCorpses", m_ListUAV[Swarm::kDrawListGargoyle].Get(), 0);
        m_List2CS->SetUAV(ctx, "necroCorpses", m_ListUAV[Swarm::kDrawListNecro].Get(), 0);
        m_List2CS->SetUAV(ctx, "skeletonCorpses", m_ListUAV[Swarm::kDrawListSkeleton].Get(), 0);
        m_List2CS->SetUAV(ctx, "wardenCorpses", m_ListUAV[Swarm::kDrawListWarden].Get(), 0);
        m_List2CS->BindUAVs(ctx);
        ctx->Dispatch((Swarm::kMaxCorpses + 63) / 64, 1, 1);
        m_List2CS->UnbindSRVs(ctx);
        m_List2CS->UnbindUAVs(ctx);
    }

    // 面の固定エリート
    if (m_List3CS)
    {
        m_List3CS->WriteBuffer(ctx, 4, listCB);
        m_List3CS->Bind(ctx);
        m_List3CS->SetSRV(ctx, "corpses", m_SRV.Get());
        m_List3CS->SetUAV(ctx, "eliteACorpses", m_ListUAV[Swarm::kDrawListEliteA].Get(), 0);
        m_List3CS->SetUAV(ctx, "eliteBCorpses", m_ListUAV[Swarm::kDrawListEliteB].Get(), 0);
        m_List3CS->BindUAVs(ctx);
        ctx->Dispatch((Swarm::kMaxCorpses + 63) / 64, 1, 1);
        m_List3CS->UnbindSRVs(ctx);
        m_List3CS->UnbindUAVs(ctx);
    }
}

// ============================================================
// 砕け散る部品を描く。雑魚と同じ網・同じ PS・同じテクスチャの切り替え（自爆兵は自分のテクスチャ、幽霊は半透明）。
// VS だけ SwarmCorpseVS に差し替え、submesh（部品）毎に CorpseCB.part を入れて間接描画
// ============================================================
void SwarmCorpses::Render(ID3D11DeviceContext* ctx, const RenderInputs& in)
{
    if (!style.enabled || !m_VS || !in.material || !in.model || !in.ps || !in.looks || m_DrawArgs[0].empty()) return;

    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();
    MVPBuffer cb;   // World は単位行列のまま
    cb.View = in.view;
    cb.Projection = in.proj;
    // Material::Bind は VS も入れ直すので、その後で砕け散りの VS に差し替える
    auto bindVS = [&]()
        {
            in.material->Bind(ctx);
            ctx->PSSetSamplers(0, 1, &samp);
            m_VS->Bind(ctx);
            m_VS->WriteBuffer(ctx, 0, &cb);
            m_VS->WriteBuffer(ctx, 2, in.ai);     // 体の大きさ
            m_VS->WriteBuffer(ctx, 5, in.kind);   // エリート・Boss の倍率、幽霊の見た目
            m_VS->SetSRV(ctx, "corpses", m_SRV.Get());
        };
    bindVS();

    Swarm::CorpseCB ccb;
    ccb.time = in.clock;
    ccb.life = style.life;
    ccb.gravity = style.gravity;
    ccb.fling = style.fling;
    ccb.up = style.up;
    ccb.spin = style.spin;
    ccb.bounce = style.bounce;
    ccb.flash = style.flash;
    ccb.flashTime = style.flashTime;
    ccb.shrinkStart = style.shrinkStart;
    for (int p = 0; p < 8; ++p) ccb.pivot[p] = in.pivots ? in.pivots[p] : Vector4::Zero;

    const auto& subs = in.model->GetSubMeshes();
    for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
    {
        if (k == Swarm::kDrawListGhost)
        {
            bindVS();   // 雑魚のテクスチャに戻す
            const float bf[4] = { 0, 0, 0, 0 };
            ctx->OMSetBlendState(RenderStates::Get().AlphaBlend(), bf, 0xFFFFFFFF);
        }
        else if (Texture* albedo = in.looks->Albedo(k))
            in.ps->SetTexture(ctx, 0, albedo);
        else if (k != Swarm::kDrawListMob)
            bindVS();   // 自分のテクスチャが無い種類は雑魚のテクスチャに戻す
        m_VS->SetSRV(ctx, "corpseList", m_ListSRV[k].Get());

        for (size_t i = 0; !in.looks->HideBody(k) && i < subs.size() && i < m_DrawArgs[k].size(); ++i)   // 飾りだけの敵は体を砕かない
        {
            if (!subs[i].mesh || !m_DrawArgs[k][i]) continue;
            ccb.part = (uint32_t)i;
            m_VS->WriteBuffer(ctx, 4, &ccb);
            subs[i].mesh->DrawIndexedInstancedIndirect(ctx, m_DrawArgs[k][i].Get(), 0);
        }
        in.looks->RenderCorpse(ctx, k, *m_VS, *in.ps, ccb);   // 部品に付いた飾りも一緒に飛ぶ
        if (k == Swarm::kDrawListGhost)
        {
            const float bf[4] = { 0, 0, 0, 0 };
            ctx->OMSetBlendState(RenderStates::Get().Opaque(), bf, 0xFFFFFFFF);
        }
    }
    // 次のフレームの Compute が UAV として使うので外す
    m_VS->UnbindSRVs(ctx);
}
