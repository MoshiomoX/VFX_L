// ============================================================
// SwarmSystemFields.cpp
// 外の場（燃えている草・凍った池）が雑魚に効く分の入力。
// 燃えている草の上の雑魚へのダメージ（SwarmAreaDamageCS）と、凍った池の上で体を持ち上げる（SwarmEnemyMoveCS）。
// 草の火の粒子は SwarmGroundEmit
// ============================================================
#include "Swarm/SwarmSystem.h"

void SwarmSystem::SetGrassFireDamage(ID3D11ShaderResourceView* fireMap, const DirectX::SimpleMath::Vector2& origin,
    const DirectX::SimpleMath::Vector2& size, float damage, float tick)
{
    m_FireMapSRV = (damage > 0.0f) ? fireMap : nullptr;
    auto& b = GetKindParams();
    b.fireOn = m_FireMapSRV ? 1.0f : 0.0f;
    b.fireDamage = damage;
    b.fireTick = tick;
    b.fireOriginX = origin.x;
    b.fireOriginZ = origin.y;
    b.fireSizeX = size.x;
    b.fireSizeZ = size.y;
}

void SwarmSystem::SetIceMaps(ID3D11ShaderResourceView* ice, ID3D11ShaderResourceView* pondTop)
{
    m_IceMapSRV = ice;
    m_PondTopSRV = pondTop;
    GetKindParams().iceOn = (ice && pondTop) ? 1.0f : 0.0f;
}
