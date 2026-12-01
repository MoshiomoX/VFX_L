// ============================================================
// SwarmOrbLooks.h
// 経験値オーブの見た目（SwarmOrbVS / SwarmOrbPS / SwarmOrbEmitCS）。
// 自発光の宝石（双角錐）。待機中は浮き沈み・自転・脈動（スロット毎に位相をずらす）。
// 吸い寄せられると長軸をプレイヤーへ傾けて引き伸ばし、pullColor へ寄って明るくなり、
// ExpOrbTrail.json の粒子を尾に出す。色は linear HDR（Bloom の閾値は 1）。
// オーブの池と吸い寄せ・取得（SwarmOrbMoveCS）は SwarmSystem が持つ。ここは描くのと尾の粒子だけ
// ============================================================
#pragma once
#include "Swarm/SwarmCoreTypes.h"
#include "Swarm/SwarmCBs.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <memory>

class VertexShader;
class PixelShader;
class ComputeShader;
class Material;
class Model;
class GPUParticleSystem;
struct MVPBuffer;
struct LightBuffer;
struct GlobalCB;

class SwarmOrbLooks
{
public:
    struct Style
    {
        float scale = 1.0f;             // 網の倍率（網は赤道の半径 0.13m、高さ 0.4m）
        float bobHeight = 0.08f;        // 浮き沈みの振幅 m
        float bobSpeed = 2.5f;          // rad/s
        float spinSpeed = 2.0f;         // 長軸まわりの自転 rad/s
        float pulseAmount = 0.08f;      // 大きさの脈動 1 ± これ
        float pulseSpeed = 4.0f;        // rad/s
        float fullPullSpeed = 12.0f;    // 吸い寄せの速さがこれ（m/s）で見た目の変化が最大
        float stretchPerSpeed = 0.06f;  // 1 m/s 毎に伸びる割合（体積は保つ）
        float stretchMax = 0.8f;        // 伸びの上限（1 + これ 倍）
        float tiltMax = 1.3f;           // 長軸をプレイヤーへ傾ける最大角 rad
        float pullGlow = 1.8f;          // 吸い寄せ中の明るさの倍率
        DirectX::SimpleMath::Vector4 idleColor = { 0.20f, 0.65f, 1.00f, 1.0f };
        DirectX::SimpleMath::Vector4 pullColor = { 0.55f, 0.95f, 1.00f, 1.0f };
        float emissive = 1.6f;          // 本体の明るさ（色 × これ）
        float facet = 0.55f;            // 面の陰影（0 = 一様に光る / 1 = 太陽の向きで面毎に明暗）
        float rimGain = 1.2f;           // 縁の光（fresnel）
        float rimPower = 2.5f;
        float glintGain = 1.5f;         // 太陽の鋭いきらめき
        float glintPower = 24.0f;
        DirectX::SimpleMath::Vector4 rimColor = { 0.60f, 0.90f, 1.00f, 1.0f };
        bool  trail = true;             // 吸い寄せ中の尾（粒子）
        float trailMinSpeed = 3.0f;     // m/s。これより速く吸い寄せられている物だけ尾を出す
    };
    Style look;

    // ---- SwarmSystem から呼ぶ ----
    // VS / PS / 網と尾の CS を読む。失敗した物は描かない / 尾を出さないだけ
    void Initialize(ID3D11Device* device);
    // 尾のレシピ表の番号（VFX レシピ表を作った後。0 = 無し）
    void SetTrailVfx(uint32_t vfx) { m_TrailVfx = vfx; }

    // 尾の粒子の発射に使う物（SwarmSystem が持つ）
    struct EmitInputs
    {
        GlobalCB* global = nullptr;
        Swarm::FrameCB* frame = nullptr;
        ID3D11ShaderResourceView* orbs = nullptr;
        ID3D11ShaderResourceView* orbStates = nullptr;
        ID3D11ShaderResourceView* recipes = nullptr;
        ID3D11ShaderResourceView* emitters = nullptr;
        GPUParticleSystem* particles = nullptr;
        ID3D11UnorderedAccessView* emitBudget = nullptr;   // 弾・範囲の発射と共有の空きの予約
    };
    // 吸い寄せ中のオーブから尾の粒子を出す（Flush の中、弾・範囲・風源の後）
    void DispatchTrail(ID3D11DeviceContext* ctx, const EmitInputs& in);

    // 全スロットを DrawInstanced し、死んだ物は VS が潰す（RenderOpaque の中、砕け散りの後）。
    // cb = 雑魚と同じ row_major の View / Proj、light = 雑魚と同じ光（cameraPosition 入り）
    void Render(ID3D11DeviceContext* ctx, MVPBuffer& cb, LightBuffer& light, ID3D11SamplerState* samp,
        float clock, ID3D11ShaderResourceView* orbs, ID3D11ShaderResourceView* orbStates);

private:
    std::shared_ptr<VertexShader> m_VS;
    std::shared_ptr<PixelShader>  m_PS;         // 自発光の宝石（SwarmOrbPS）
    std::shared_ptr<Material>     m_Material;
    std::shared_ptr<Model>        m_Model;      // 双角錐（PrimitiveBuilder::CreateBipyramid）
    // 吸い寄せ中のオーブから粒子（SwarmEmitCS と同じ発射。レシピは VFXId::ExpOrbTrail 固定）
    std::shared_ptr<ComputeShader> m_EmitCS;
    uint32_t m_TrailVfx = 0;
};
