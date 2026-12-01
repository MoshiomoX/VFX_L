// ============================================================
// SwarmSystemElites.cpp
// 面の固定エリート（各面 2 体、どれも「予告を避ける」型）の GPU 側の準備。
//   ・生きている一覧：SwarmEnemyKindList2CS の u5 / u6（CompactCS は mobList に入れない）
//   ・様子のリードバック：同じ CS の u7 に EliteInfoBlock（数 + 槽・種類・HP・位置）。Boss の BossInfo と同じく 3 枚の staging を輪転
//   ・砕け中の一覧：SwarmCorpseList3CS（SwarmCorpses）
// 技・アフィックス・予告・当たりは CPU（Enemy/EliteAttacks）。GPU への指示は KindCB::eliteCmd / eliteMove
// ============================================================
#include "Swarm/SwarmSystem.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"

bool SwarmSystem::LoadEliteAssets(ID3D11Device* device)
{
    // 様子の置き場（raw。先頭 16B = 数）
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(Swarm::EliteInfoBlock);
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    if (FAILED(device->CreateBuffer(&bd, nullptr, &m_EliteInfoBuffer))) return false;
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
    ud.Format = DXGI_FORMAT_R32_TYPELESS;
    ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
    ud.Buffer.NumElements = sizeof(Swarm::EliteInfoBlock) / 4;
    if (FAILED(device->CreateUnorderedAccessView(m_EliteInfoBuffer.Get(), &ud, &m_EliteInfoUAV))) return false;

    return true;
}

// SwarmEnemyKindList2CS の前：数を 0 に戻す（CS が InterlockedAdd で数える）
void SwarmSystem::ClearEliteInfo()
{
    if (!m_EliteInfoUAV) return;
    const UINT zero[4] = { 0, 0, 0, 0 };
    m_Context->ClearUnorderedAccessViewUint(m_EliteInfoUAV.Get(), zero);
}
