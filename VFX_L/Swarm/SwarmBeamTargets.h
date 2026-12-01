// ============================================================
// SwarmBeamTargets.h
// 光線の標的探し（SwarmBeamTargetCS）。チャンネル毎に「捕まえた敵を追う / 死んだら向きに近い敵へ乗り換える /
// 連鎖でその敵の近くの別の敵を探す」を GPU で決め、StagingRing で 3 枚輪転して読み戻す（2〜3 フレーム遅れ）。
// 光線そのもの（カプセルの範囲）は SwarmSystem::SetBeam。ゲーム側は SwarmSystem::BeamTargets() から使う
// ============================================================
#pragma once
#include "Swarm/StagingRing.h"
#include "Swarm/SwarmCBs.h"
#include "Swarm/SwarmReadbackTypes.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>

class ComputeShader;

class SwarmBeamTargets
{
public:
    // 依頼。cmd = Swarm::kBeamTarget*。毎フレーム呼ぶ（次の Flush で効く）。
    // serial はその光線の通し番号（チャンネルは使い回すので、答えがどの光線の物かを見分ける）。
    // exclude: 連鎖（kBeamTargetChain）で除く敵のスロット 3 つ（nullptr = 除かない）
    void Set(uint32_t ch, uint32_t cmd, const DirectX::SimpleMath::Vector3& origin,
        const DirectX::SimpleMath::Vector3& dir, float length, const DirectX::SimpleMath::Vector3& seek, uint32_t serial,
        const uint32_t* exclude = nullptr);
    // 読み戻した標的の位置。serial が違う / 標的が無ければ false
    bool Get(uint32_t ch, uint32_t serial, DirectX::SimpleMath::Vector3& pos) const;
    // 同上、答えの有無も見分ける（連鎖の跳ぶ先）:-1 = まだ答えが来ていない（serial が違う）、
    // 0 = 答えは来たが敵が居ない、1 = 居る（pos / slot に入る）
    int Query(uint32_t ch, uint32_t serial, DirectX::SimpleMath::Vector3& pos, uint32_t& slot) const;

    // ---- SwarmSystem から呼ぶ ----
    bool CreateBuffers(ID3D11Device* device, ID3D11DeviceContext* ctx);   // 答えの buffer と staging
    bool LoadShader(ID3D11Device* device);
    // 使っている光線が有れば標的を決めて staging へ写す（Flush の固定ステップの後。敵の位置が決まってから）
    void Dispatch(ID3D11DeviceContext* ctx, Swarm::FrameCB& frame, ID3D11ShaderResourceView* enemies,
        ID3D11ShaderResourceView* enemyStates, ID3D11ShaderResourceView* enemyExtra);
    // 一番古い staging を読む（Flush の頭。待たない。読めなければ前回の答えのまま）
    void ReadBack(ID3D11DeviceContext* ctx);

private:
    Swarm::BeamTargetCB m_CB = {};
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_Buffer;   // 32B × kMaxBeams（RAW）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_UAV;
    StagingRing m_Staging;
    Swarm::BeamTarget m_Targets[Swarm::kMaxBeams];   // 最後に読めた答え
    std::shared_ptr<ComputeShader> m_CS;
};
