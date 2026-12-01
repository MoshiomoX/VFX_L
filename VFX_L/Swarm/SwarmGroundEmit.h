// ============================================================
// SwarmGroundEmit.h
// 地面と砂旋から出す粒子（燃えている草・砂漠の陽炎・風に舞う砂・砂旋の足元の砂埃）。
// どれも弾・範囲の発射（SwarmSystem::DispatchEmit）の直後に回し、空きの予約（emitBudget）と空き数（deadCount）を
// 同じフレームで共有する（足りない時に先に削られるのは、後に回るこちらと経験値オーブの尾）。
//   ・草の火・陽炎・舞う砂：GrassFireEmitCS を入力（GroundEmitInput）を替えて回す
//   ・砂旋の砂埃：SwarmTornadoEmitCS が TornadoDust.json を出す（屈折 + 薄い白の煙団が軸の周りを回り上がる、少量の砂粒）
// ゲーム側は SwarmSystem::GroundEmit() から使う。
// ============================================================
#pragma once
#include "Swarm/SwarmFireEmit.h"
#include <d3d11.h>
#include <memory>

class ComputeShader;
class GPUParticleSystem;

class SwarmGroundEmit
{
public:
    // 砂旋の足元の砂埃（風は SwarmWindSources::tornado）
    struct TornadoDustStyle
    {
        bool  enabled = true;
        float rate = 1.0f;    // レシピの発射率に掛ける
        float swirl = 6.0f;   // 砂埃に足す軸回りの速さ m/s（砂と煙団が巻き上がって見える）
    };
    TornadoDustStyle tornadoDust;

    // 毎フレーム Flush の前に渡す。null = 出さない
    void SetGrassFire(const GroundEmitInput* in);   // 燃えている草（GrassFireField）
    void SetSandHaze(const GroundEmitInput* in);    // 熱い砂の陽炎（SandField）
    void SetSandDust(const GroundEmitInput* in);    // 風に舞う砂（SandField。channel 1）

    // ---- SwarmSystem から呼ぶ ----
    // CS を読む（無くてもその粒子が出ないだけ）
    void Initialize(ID3D11Device* device);
    // 砂埃のレシピ表の番号（VFX レシピ表を作った後。0 = 無し）
    void SetTornadoDustVfx(uint32_t vfx) { m_TornadoDustVfx = vfx; }

    // 発射に使う物（SwarmSystem が持つ）
    struct DispatchInputs
    {
        ID3D11ShaderResourceView* recipes = nullptr;
        ID3D11ShaderResourceView* emitters = nullptr;
        GPUParticleSystem* particles = nullptr;
        ID3D11UnorderedAccessView* emitBudget = nullptr;
        ID3D11ShaderResourceView* enemies = nullptr;
        ID3D11ShaderResourceView* enemyStates = nullptr;
        ID3D11ShaderResourceView* enemyExtra = nullptr;
        float footY = 0.0f;        // 雑魚の中心 → 足元
        float footRadius = 0.0f;   // 砂旋の当たりの半径
    };
    // 草の火 → 陽炎 → 舞う砂 → 砂旋の砂埃（Flush の中、弾・範囲の発射の直後）
    void Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt, float totalTime);

private:
    void DispatchGround(ID3D11DeviceContext* ctx, const DispatchInputs& in, const GroundEmitInput& g,
        float dt, float totalTime, uint32_t seedXor);
    void DispatchTornadoDust(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt, float totalTime);

    std::shared_ptr<ComputeShader> m_FireEmitCS;      // Shader/Grass/GrassFireEmitCS
    std::shared_ptr<ComputeShader> m_TornadoEmitCS;   // 足元の砂埃（TornadoDust のレシピ）
    uint32_t m_TornadoDustVfx = 0;
    GroundEmitInput m_GrassFire;
    bool m_HasGrassFire = false;
    GroundEmitInput m_SandHaze;
    bool m_HasSandHaze = false;
    GroundEmitInput m_SandDust;
    bool m_HasSandDust = false;
};
