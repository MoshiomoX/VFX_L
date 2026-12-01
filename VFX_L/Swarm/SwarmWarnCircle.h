// ============================================================
// SwarmWarnCircle.h
// 地面の警告の輪 1 つ分（Boss のスラム・エリートの予告など）。CPU が毎フレーム並べて
// SwarmGroundMarks::SetWarnCircles に渡し、SwarmWarnRingVS が描く。
// ============================================================
#pragma once
#include <SimpleMath.h>

namespace Swarm
{
    struct WarnCircle
    {
        DirectX::SimpleMath::Vector3 center;   // 地面の高さ（y = 地形）
        float radius = 3.0f;
        float progress = 0.0f;                 // 0..1：中の円が広がり、1 で縁に届く（= 爆発）。負 = 縁だけ（中を塗らない）
        // > 0：半径 radius・幅 band m の帯として描く（Boss の衝撃波）。帯は一点ずつ地面に沿う
        // （普通の輪は中心の高さ ±0.6m に抑えるので、半径 20m を超えると丘で浮く / 埋まる）
        float band = 0.0f;
        // 円以外の形（面の固定エリートの予告）：yaw = 向き（ラジアン、+Z が 0）、shape > 0 = 扇（半角 rad、半径 radius。
        // 炎のブレス）、shape < 0 = 帯（幅 -shape m、中心から yaw の向きへ長さ radius。矢・突進）。どちらも progress で根元から先へ塗る
        float yaw = 0.0f;
        float shape = 0.0f;
    };
    static_assert(sizeof(WarnCircle) == 32, "WarnCircle: SwarmWarnRingVS の SwarmWarnCircle（32B）と不一致");
    constexpr int kMaxWarnCircles = 64;   // 1 フレームに置ける数（投石雨・突進の道筋で多い）
}
