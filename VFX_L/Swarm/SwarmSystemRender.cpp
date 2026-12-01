// ============================================================
// SwarmSystemRender.cpp
// 描画の本体（RenderOpaque / RenderOverlay）と死骸・液面・Sprite の描画。
// ============================================================
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmOrbLooks.h"
#include "Swarm/SwarmGroundMarks.h"
#include "Swarm/SwarmEnemyOverlay.h"
#include "Swarm/SwarmKindProps.h"
#include "Swarm/SwarmListLooks.h"
#include "Swarm/SwarmCorpses.h"
#include "Swarm/SwarmReadback.h"
#include "Swarm/SwarmDrawInputs.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Particle/GPUParticleSystem.h"
#include "Graphics/Shader/VertexShader.h"
#include "Graphics/Shader/PixelShader.h"
#include "Graphics/Renderer/RenderStates.h"
#include "Graphics/Renderer/Renderer.h"   // DissolveCB / MVPBuffer
#include "Camera/CameraBase.h"
#include "Graphics/Model/Model.h"
#include "Graphics/Material/Material.h"
#include "Graphics/PrimitiveBuilder.h"
#include "Graphics/Model/SkinnedModel.h"
#include "Graphics/Light/PointLightManager.h"
#include "Manager/ResourceManager.h"
#include "ResourcePaths.h"
#include "World/GridWorld.h"
#include "VFX_Editor/VFXSpriteRenderer.h"   // VFXSpriteCameraCB
#include "VFX_Editor/VFXLiquidRenderer.h"   // 液溜まりの CameraCB / FrameCB（CPU の経路と同じ並び）

using namespace DirectX::SimpleMath;
using Microsoft::WRL::ComPtr;

// ============================================================
// 液溜まり（GPU の範囲の Liquid entry）
// 範囲の全槽を地面の格子 1 枚ずつ（LIQUID_GRID^2 の四角、頂点バッファ無し）。
// 死んだ槽・レシピに液体が無い範囲は VS が潰す。PS は CPU の経路と同じ VFXLiquidPS。
// 深度テストあり・書き込み無し、乗算済み alpha（外側の光は alpha 0 = 加算）。
// 雑魚・オーブの後、足元の丸い影の前（雑魚の影が液面に落ちる）。点光源はまだ繋がっている
// ============================================================
void SwarmSystem::RenderLiquids(CameraBase* camera, const LightBuffer& light)
{
    if (!liquids || !m_LiquidVS || !m_LiquidPS || !m_HeightSRV) return;
    if (m_VFX.GetLiquidDefCount() == 0 || !m_VFX.GetLiquidDefSRV() || !m_VFX.GetRecipeLiquidSRV()) return;

    VFXLiquidRenderer::CameraCB cam;
    cam.viewProj = camera->GetViewMatrix() * camera->GetProjectionMatrix();
    cam.hasTerrain = 1u;
    VFXLiquidRenderer::FrameCB frame;
    frame.time = m_AnimClock;
    LightBuffer l = light;   // cameraPosition は Render が入れ直した物

    m_LiquidVS->WriteBuffer(m_Context, 0, &cam);
    m_LiquidVS->WriteBuffer(m_Context, 1, &m_CachedFrameCB);   // 地形の格子
    m_LiquidPS->WriteBuffer(m_Context, 0, &l);
    m_LiquidPS->WriteBuffer(m_Context, 1, &frame);

    m_LiquidVS->SetSRV(m_Context, "areas", m_AreaSRV.Get());
    m_LiquidVS->SetSRV(m_Context, "areaStates", m_AreaStateSRV.Get());
    m_LiquidVS->SetSRV(m_Context, "areaTrack", m_AreaTrackSRV.Get());
    m_LiquidVS->SetSRV(m_Context, "heights", m_HeightSRV.Get());
    m_LiquidVS->SetSRV(m_Context, "recipeLiquid", m_VFX.GetRecipeLiquidSRV());
    m_LiquidVS->SetSRV(m_Context, "liquidDefs", m_VFX.GetLiquidDefSRV());
    m_LiquidPS->SetSRV(m_Context, "liquidDefs", m_VFX.GetLiquidDefSRV());

    m_LiquidVS->Bind(m_Context);
    m_LiquidPS->Bind(m_Context);
    m_Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_Context->IASetInputLayout(nullptr);
    m_Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);

    auto& rs = RenderStates::Get();
    const float blendFactor[4] = { 0, 0, 0, 0 };
    m_Context->OMSetBlendState(rs.AlphaBlend(), blendFactor, 0xFFFFFFFF);
    m_Context->OMSetDepthStencilState(rs.DepthReadOnly(), 0);
    m_Context->RSSetState(rs.CullNone());

    constexpr UINT kVerts = 16 * 16 * 6;   // LiquidCommon.hlsli の LIQUID_VERTS
    m_Context->DrawInstanced(kVerts, Swarm::kMaxAreas, 0, 0);

    // 次のフレームの Compute が UAV として使うので外す（areaTrack・areas）
    m_LiquidVS->UnbindSRVs(m_Context);
    m_LiquidPS->UnbindSRVs(m_Context);
    rs.Restore(m_Context);
}

// ============================================================
// 範囲の連番画像を描く。環の全枠を 6 頂点ずつ描き、空の枠は VS が潰す
// 混合は乗算済み alpha（加算の物は alpha 0）。深度は読むだけ
// ============================================================
void SwarmSystem::RenderSprites(CameraBase* camera)
{
    if (!camera || !m_SpriteVS || !m_SpritePS || m_VFX.GetSpriteDefCount() == 0) return;
    if (!m_VFX.GetSpriteArraySRV() || !m_VFX.GetSpriteDefSRV()) return;

    VFXSpriteCameraCB cb = VFXSpriteCameraCB::From(camera);
    m_SpriteVS->WriteBuffer(m_Context, 0, &cb);
    m_SpriteVS->Bind(m_Context);
    m_SpritePS->Bind(m_Context);

    ID3D11ShaderResourceView* vsSRV[2] = { m_SpriteSRV.Get(), m_VFX.GetSpriteDefSRV() };
    m_Context->VSSetShaderResources(0, 2, vsSRV);
    ID3D11ShaderResourceView* psSRV = m_VFX.GetSpriteArraySRV();
    m_Context->PSSetShaderResources(0, 1, &psSRV);
    ID3D11SamplerState* samp = RenderStates::Get().PointClamp();
    m_Context->PSSetSamplers(0, 1, &samp);

    m_Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_Context->IASetInputLayout(nullptr);
    m_Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    RenderStates::Get().ApplyAlphaBlend(m_Context);

    m_Context->DrawInstanced(6, kMaxSprites, 0, 0);

    // 次のフレームで CS が UAV として使うので必ず外す
    ID3D11ShaderResourceView* nulls[2] = {};
    m_Context->VSSetShaderResources(0, 2, nulls);
    m_Context->PSSetShaderResources(0, 1, nulls);
    RenderStates::Get().Restore(m_Context);
}
// ============================================================
// デバッグ: 判定球のワイヤーフレーム
// 全スロットを DrawInstanced し、死んだ物は VS 側でクリップ外へ畳む。
// 8192 × 64 頂点 = 約 52 万頂点。デバッグ用途なら気にしない
// ============================================================
void SwarmSystem::RenderDebug(CameraBase* camera)
{
    if (!camera || !m_DebugVS || !m_DebugPS) return;

    DebugCB cb;
    cb.view = camera->GetViewMatrix().Transpose();
    cb.proj = camera->GetProjectionMatrix().Transpose();
    m_DebugVS->WriteBuffer(m_Context, 0, &cb);

    m_DebugVS->SetSRV(m_Context, "projectiles", m_ProjSRV.Get());
    m_DebugVS->SetSRV(m_Context, "projStates", m_ProjStateSRV.Get());

    m_DebugVS->Bind(m_Context);
    m_DebugPS->Bind(m_Context);

    m_Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    m_Context->IASetInputLayout(nullptr);
    m_Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);

    m_Context->DrawInstanced(64, Swarm::kMaxProjectiles, 0, 0);

    m_DebugVS->UnbindSRVs(m_Context);
    if (m_DebugEnemyVS)
    {
        m_DebugEnemyVS->WriteBuffer(m_Context, 0, &cb);
        m_DebugEnemyVS->WriteBuffer(m_Context, 1, &m_CachedAICB);   // 半径と直線部の長さ
        m_DebugEnemyVS->SetSRV(m_Context, "enemies", m_EnemySRV.Get());
        m_DebugEnemyVS->SetSRV(m_Context, "enemyStates", m_EnemyStateSRV.Get());
        m_DebugEnemyVS->Bind(m_Context);

        m_Context->DrawInstanced(128, Swarm::kMaxEnemies, 0, 0);

        m_DebugEnemyVS->UnbindSRVs(m_Context);
    }
    RenderStates::Get().Restore(m_Context);
}
// ============================================================
// 描画の全部（不透明な物 → 半透明・重ね描き）。画面のアウトラインを間に挟むシーンは 2 つを分けて呼ぶ
// ============================================================
void SwarmSystem::Render(CameraBase* camera, const LightBuffer& light)
{
    RenderOpaque(camera, light);
    RenderOverlay(camera, light);
}

// ============================================================
// 雑魚の本描画（不透明：雑魚・砕け散り・経験値オーブ。深度を書く）
// 頂点/インデックスは1体分、インスタンス数 = プール全体。
// 生死は VS が state を見て判断する（死んだ槽は near 面の外へ畳む）
// ============================================================
void SwarmSystem::RenderOpaque(CameraBase* camera, const LightBuffer& light)
{
    if (!camera || !m_EnemyMaterial || !m_EnemyModel) return;
    const SwarmDrawInputs parts = MakeDrawInputs(camera->GetViewMatrix(), camera->GetProjectionMatrix());

    // ---- 活きスロットの一覧 → 描画 instance 数 ----
    // 描画の直前に作る（Flush 後の state が確定している）。
    // UAV を initialCount = 0 で bind すると append counter が 0 に戻る
    const bool indirect = m_EnemyCompactCS && m_AliveListUAV && !m_EnemyDrawArgs[0].empty();
    if (indirect)
    {
        // Boss の様子は毎回 0 から（居なければ alive = 0 のまま）
        const UINT zero[4] = { 0, 0, 0, 0 };
        m_Context->ClearUnorderedAccessViewUint(m_BossInfoUAV.Get(), zero);

        m_EnemyCompactCS->WriteBuffer(m_Context, 0, &m_CachedFrameCB);
        m_EnemyCompactCS->Bind(m_Context);
        m_EnemyCompactCS->SetSRV(m_Context, "enemyStates", m_EnemyStateSRV.Get());
        m_EnemyCompactCS->SetSRV(m_Context, "enemyExtra", m_EnemyExtraSRV.Get());
        m_EnemyCompactCS->SetSRV(m_Context, "enemies", m_EnemySRV.Get());
        m_EnemyCompactCS->SetSRV(m_Context, "enemyMaxHp", m_EnemyMaxHpSRV.Get());
        m_EnemyCompactCS->SetUAV(m_Context, "aliveList", m_AliveListUAV.Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "mobList", m_KindListUAV[Swarm::kDrawListMob].Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "bomberList", m_KindListUAV[Swarm::kDrawListBomber].Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "ghostList", m_KindListUAV[Swarm::kDrawListGhost].Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "splitterList", m_KindListUAV[Swarm::kDrawListSplitter].Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "bruteList", m_KindListUAV[Swarm::kDrawListBrute].Get(), 0);
        m_EnemyCompactCS->SetUAV(m_Context, "bossInfo", m_BossInfoUAV.Get());
        m_EnemyCompactCS->BindUAVs(m_Context);
        m_Context->Dispatch((Swarm::kMaxEnemies + 255) / 256, 1, 1);
        m_EnemyCompactCS->UnbindSRVs(m_Context);
        m_EnemyCompactCS->UnbindUAVs(m_Context);
        // 突撃兵・盾兵の一覧（CompactCS の UAV が足りない分）
        DispatchKindLists();
        // 普通の雑魚を近い / 遠いに分ける（LOD）
        m_LodActive = DispatchLodSplit(camera->GetPosition());

        // Boss の様子を staging へ（読むのは 2 フレーム後の Flush）
        m_Readback->CopyBossInfo(m_Context, m_BossInfoBuffer.Get());

        // 種類毎の一覧の長さ → その種類の submesh 毎の InstanceCount
        for (uint32_t k = 0; k < Swarm::kEnemyKinds; ++k)
            for (auto& args : m_EnemyDrawArgs[k])
                if (args) m_Context->CopyStructureCount(args.Get(), sizeof(uint32_t) * 1, m_KindListUAV[k].Get());
        if (m_LodActive) CopyLodCounts();   // 雑魚の部品毎の引数を近い方の長さで上書き + 遠い方
        // 部品（HP バーと影・地面の印・種類ごとの小物）の数も一覧の長さから
        m_EnemyOverlay->CopyCounts(parts);
        m_GroundMarks->CopyCounts(parts);
        m_KindProps->CopyCounts(parts);
        m_ListLooks->CopyCounts(m_Context, m_KindListUAV);   // 描画リスト毎の飾り（面の Boss・遺跡の敵）
    }

    // sampler は雑魚とオーブで共通。Material::Bind は sampler を触らないので自分で入れる
    ID3D11SamplerState* samp = RenderStates::Get().LinearWrap();

    // VS/PS/既定テクスチャをまとめて bind
    m_EnemyMaterial->Bind(m_Context);
    m_Context->PSSetSamplers(0, 1, &samp);
    PointLightManager::Get().BindPS(m_Context);   // t6/t7（雑魚とオーブ共通）

    // VS b0: VS.hlsl と同じ row_major なので Transpose しない
    MVPBuffer cb;   // World は単位行列のまま
    cb.View = camera->GetViewMatrix();
    cb.Projection = camera->GetProjectionMatrix();
    m_EnemyVS->WriteBuffer(m_Context, 0, &cb);
    // VS b2: 被弾の閃光が g_HitStun / g_HitFlash を読む（b1 の FrameCB は VS では未使用）
    m_EnemyVS->WriteBuffer(m_Context, 2, &m_CachedAICB);
    // VS b5: 自爆兵の点滅と膨らみ
    m_EnemyVS->WriteBuffer(m_Context, 5, &m_CachedKindCB);

    // PS b0: 光。cameraPosition は Renderer が DrawMesh の中でしか詰めないので自分で入れる
    LightBuffer l = light;
    l.cameraPosition = camera->GetPosition();
    m_EnemyPS->WriteBuffer(m_Context, 0, &l);
    // PS b1: 溶解は使わない（threshold < 0 で OFF）。
    // ※この PS は Renderer と別のオブジェクトなので、書かないと b1 が未定義のまま
    //   → threshold >= 0 と解釈されて全ピクセルが clip され、雑魚が丸ごと消える
    DissolveCB dcb = {};
    dcb.threshold = -1.0f;
    m_EnemyPS->WriteBuffer(m_Context, 1, &dcb);

    m_EnemyVS->SetSRV(m_Context, "enemies", m_EnemySRV.Get());
    m_EnemyVS->SetSRV(m_Context, "enemyStates", m_EnemyStateSRV.Get());
    m_EnemyVS->SetSRV(m_Context, "enemyExtra", m_EnemyExtraSRV.Get());
    m_EnemyVS->SetSRV(m_Context, "enemyStatus", m_EnemyStatusSRV.Get());   // 凍った敵は姿勢を止めて氷色に
    if (m_IceMapSRV && m_PondTopSRV)
    {
        m_EnemyVS->SetSRV(m_Context, "g_IceMap", m_IceMapSRV.Get());      // 氷の上の体を持ち上げる
        m_EnemyVS->SetSRV(m_Context, "g_PondTop", m_PondTopSRV.Get());
    }
    m_EnemyVS->SetSRV(m_Context, "enemyPoison", m_EnemyPoisonSRV.Get()); // 毒素が残っている敵は緑に
    // 部品アニメの表（無ければ未 bind のまま。VS は enabled = 0 で読まない）
    if (m_PartAnimSRV)
        m_EnemyVS->SetSRV(m_Context, "partAnim", m_PartAnimSRV.Get());
    m_EnemyAnim.time = m_AnimClock;
    m_EnemyAnim.walkRate = enemyWalkAnimRate;

    // VS は一覧（aliveList の名前で繋ぐ）経由でしかスロットを引かないので、間接引数が無い時は描かない。
    // 種類毎に一覧とテクスチャ（t0）を差し替えて同じメッシュを描く。雑魚のテクスチャは Material::Bind が入れた物
    const auto& subs = m_EnemyModel->GetSubMeshes();
    // 陣営のアウトライン：敵はステンシルに 2 を書く（PostProcess/Outline が赤い線にする）。描き終えたら元へ
    m_Context->OMSetDepthStencilState(RenderStates::Get().DepthStencilWrite(), 2);
    for (uint32_t k = 0; indirect && k < Swarm::kEnemyKinds; ++k)
    {
        const bool lodMob = m_LodActive && k == Swarm::kDrawListMob;
        m_EnemyVS->SetSRV(m_Context, "aliveList", lodMob ? m_LodNearSRV.Get() : m_KindListSRV[k].Get());
        if (Texture* albedo = m_ListLooks->Albedo(k))
            m_EnemyPS->SetTexture(m_Context, 0, albedo);
        else if (k != Swarm::kDrawListMob && k != Swarm::kDrawListGhost)
        {
            m_EnemyMaterial->Bind(m_Context);   // 自分のテクスチャが無い種類は雑魚のテクスチャに戻す
            m_Context->PSSetSamplers(0, 1, &samp);
        }
        if (k == Swarm::kDrawListGhost)
        {
            // 幽霊：雑魚のテクスチャに戻し、alpha blend（乗算済み: 色はそのまま足され、alpha 分だけ後ろが消える = 光る半透明）。
            // 深度は書く（後から描くオーブ・粒子が幽霊の奥にある時に正しく隠れる）
            m_EnemyMaterial->Bind(m_Context);
            m_Context->PSSetSamplers(0, 1, &samp);
            const float bf[4] = { 0, 0, 0, 0 };
            m_Context->OMSetBlendState(RenderStates::Get().AlphaBlend(), bf, 0xFFFFFFFF);
        }

        for (size_t i = 0; !m_ListLooks->HideBody(k) && i < subs.size() && i < m_EnemyDrawArgs[k].size(); ++i)   // 飾りだけの敵は体を描かない
        {
            if (!subs[i].mesh || !m_EnemyDrawArgs[k][i]) continue;
            // VS b4: どの部品を描いているか（部品アニメの表の列）
            m_EnemyAnim.part = (uint32_t)i;
            m_EnemyVS->WriteBuffer(m_Context, 4, &m_EnemyAnim);
            subs[i].mesh->DrawIndexedInstancedIndirect(m_Context, m_EnemyDrawArgs[k][i].Get(), 0);
        }
        if (lodMob) RenderLodFar();   // 遠い雑魚は合わせた網で 1 回
        m_ListLooks->Render(m_Context, k, *m_EnemyVS, *m_EnemyPS, m_EnemyAnim);   // 体と同じ VS で、部品に付いた飾り・体の周りを回る岩・翼（Boss・遺跡の敵）
        if (k == Swarm::kDrawListGhost)
        {
            const float bf[4] = { 0, 0, 0, 0 };
            m_Context->OMSetBlendState(RenderStates::Get().Opaque(), bf, 0xFFFFFFFF);
        }
    }
    // 次のフレームの Compute が UAV として使うので必ず外す
    m_EnemyVS->UnbindSRVs(m_Context);
    // 盾兵の盾（敵の一部なのでステンシル 2 のまま。赤い陣営の縁取りが盾まで回る）
    if (indirect)
    {
        m_KindProps->RenderBodies(parts);   // 盾 → トゲ玉の体 → 砂潜りの砂の山
        // 砂旋の体は CPU のエフェクト（Enemy/SandTornadoFx）が描くので、ここでは描かない
    }
    m_Context->OMSetDepthStencilState(RenderStates::Get().DepthDefault(), 0);   // 砕け散り・オーブはステンシル無し

    // ---- 死んだ敵の砕け散り（同じ網・同じ PS。VS だけ差し替え）----
    {
        SwarmCorpses::RenderInputs rin;
        rin.view = cb.View;
        rin.proj = cb.Projection;
        rin.ai = &m_CachedAICB;
        rin.kind = &m_CachedKindCB;
        rin.material = m_EnemyMaterial.get();
        rin.model = m_EnemyModel.get();
        rin.ps = m_EnemyPS.get();
        rin.looks = m_ListLooks.get();
        rin.pivots = m_PartPivots;
        rin.clock = m_AnimClock;
        m_Corpses->Render(m_Context, rin);
    }

    // ---- 経験値オーブ（自発光の宝石）----
    m_OrbLooks->Render(m_Context, cb, l, samp, m_AnimClock, m_OrbSRV.Get(), m_OrbStateSRV.Get());

    // ---- 凍った敵の氷（半透明。深度は読むだけなので不透明物の一番最後）----
    // 生きている敵の一覧から描くので、一覧を作った時だけ（敵の体と同じ）
    if (indirect)
        m_KindProps->RenderIce(parts);
}

// ============================================================
// 半透明・重ね描き（液面・足元の影・警告の輪・HP バー。深度は読むだけ）。
// トゥーンのアウトラインは RenderOpaque との間に描くので、アウトラインがこれらの上に乗らない
// ============================================================
void SwarmSystem::RenderOverlay(CameraBase* camera, const LightBuffer& light)
{
    if (!camera || !m_EnemyMaterial || !m_EnemyModel) return;
    const bool indirect = m_EnemyCompactCS && m_AliveListUAV && !m_EnemyDrawArgs[0].empty();
    LightBuffer l = light;
    l.cameraPosition = camera->GetPosition();

    // ---- 液溜まり（Liquid entry。点光源を外す前に：毒の池の緑の光が液面に映る）----
    PointLightManager::Get().BindPS(m_Context);   // 間に草などが入っても液面が点光源を読めるように
    RenderLiquids(camera, l);
    PointLightManager::Get().UnbindPS(m_Context);

    // ---- 足元の丸い影 → 地面の予告の印 → 頭上の HP バー（雑魚の後。深度は読むだけ）----
    const SwarmDrawInputs parts = MakeDrawInputs(camera->GetViewMatrix(), camera->GetProjectionMatrix());
    if (indirect)
        m_EnemyOverlay->RenderBlobShadows(parts);
    m_GroundMarks->Render(parts, indirect);
    if (indirect)
        m_EnemyOverlay->RenderHpBars(parts);
}
