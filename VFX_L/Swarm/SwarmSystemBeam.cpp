// ============================================================
// SwarmSystemBeam.cpp
// 光線（カプセルの範囲）の起点 / 終点。標的探しは SwarmBeamTargets
// ============================================================
#include "Swarm/SwarmSystem.h"

using namespace DirectX::SimpleMath;

// 光線の起点 / 終点（次の固定ステップから AreaTickCS がカプセル型の範囲へ写す）
void SwarmSystem::SetBeam(uint32_t ch, const Vector3& start, const Vector3& end, float radius, bool active)
{
    if (ch >= Swarm::kMaxBeams) return;
    m_CachedBeamCB.start[ch] = { start.x, start.y, start.z, radius };
    m_CachedBeamCB.end[ch] = { end.x, end.y, end.z, active ? 1.0f : 0.0f };
}
