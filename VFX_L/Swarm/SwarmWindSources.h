// ============================================================
// SwarmWindSources.h
// 局所の風源の表（砂旋・渦・CPU の突風 → 草・落ち葉・粒子・マント）。
//   ・GPU の表：SwarmWindSourceCS が毎フレーム生きている砂旋と引き寄せの範囲（渦）から書き、CPU の風源も足す
//   ・CPU の風源：AddBurst（寿命つきの突風）と AddFrameSource（このフレームだけ。動く竜巻）
//   ・CPU の写し：表を StagingRing で読み戻した LocalWind（2〜3 フレーム遅れ。マント・転がり草が読む）
// ゲーム側は SwarmSystem::Wind() から使う。
// ============================================================
#pragma once
#include "Swarm/StagingRing.h"
#include "Swarm/SwarmWindTypes.h"
#include "World/LocalWind.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <vector>

class ComputeShader;

class SwarmWindSources
{
public:
    // 砂旋の風。砂旋 1 本 = 風源 1 つ：
    // 届く距離 = 当たりの半径 × radiusMul、縁の接線の速さ swirl、芯の上昇 updraft、縁の吸い込み inflow。
    // 草が輪になってなびき、落ち葉 / 砂屑が巻き上がり、煙が周りを回る（GrassVS / DebrisUpdateCS / ParticleUpdateCS）
    struct TornadoStyle
    {
        bool  enabled = true;
        float growTime = 0.3f;    // 生まれて風が強まる / 消える前に弱まる秒（風源の fade）
        float radiusMul = 11.0f;  // 当たりの半径 0.48m × 11 ≒ 5.3m
        float swirl = 13.0f;      // m/s
        float updraft = 4.5f;     // m/s（落ち葉の終端の落下 2.5 m/s より速い = 芯の近くは浮く）
        float inflow = 1.8f;      // m/s
    };
    TornadoStyle tornado;

    // 引き寄せの範囲（渦）の風。渦 1 つ = 風源 1 つ（中心 = 範囲の中心を地面へ、届く距離 = 範囲の半径 × radiusMul）。
    // 草が渦の方へなびいて回り、落ち葉 / 砂屑と受風の粒子が中心へ吸い込まれる。消える前 fadeTime 秒で弱まる
    struct VortexStyle
    {
        bool  enabled = true;
        float radiusMul = 1.6f;   // 範囲の半径 × これ = 風の届く距離（敵を引く範囲より少し広い）
        float swirl = 9.0f;       // m/s
        float updraft = 1.5f;     // m/s
        float inflow = 7.0f;      // m/s（吸い込みが主役）
        float groundY = -0.9f;    // 範囲の中心（弾の高さ）→ 地面
        float fadeTime = 0.35f;   // 消える前に弱まる秒
    };
    VortexStyle vortex;

    // CPU の風源（突風など）：life 秒だけ表に載る渦（swirl / updraft / inflow）+ 一方向の押し（dir × push）。
    // fade は出入りで滑らかに（sin）。一度に kMaxWindSources − 砂旋の数まで。Dispatch の中で歳を進める
    struct Burst
    {
        DirectX::SimpleMath::Vector3 pos;
        float radius = 2.5f;
        float swirl = 8.0f, updraft = 2.0f, inflow = 0.8f;
        DirectX::SimpleMath::Vector2 dir;   // 押す向き（xz 単位。0 = 押さない）
        float push = 0.0f;
        float life = 0.4f;
        float age = 0.0f;
        bool  self = false;   // プレイヤー自身の突風：草・落ち葉・粒子は吹くが、マントは受けない
    };
    void AddBurst(const Burst& b) { if (m_Bursts.size() < Swarm::kMaxWindSources) m_Bursts.push_back(b); }
    // このフレームだけの CPU の風源（動く竜巻）：毎フレーム出し直す物。次の Dispatch で表に載せて捨てる
    void AddFrameSource(const Swarm::WindSource& w) { if (m_FrameSources.size() < Swarm::kMaxWindSources) m_FrameSources.push_back(w); }

    // 風源の表（Swarm::WindSource × kMaxWindSources。草・落ち葉・粒子が SwarmSystem::Flush の後に読む）
    ID3D11ShaderResourceView* SRV() const { return m_SourceSRV.Get(); }
    // 表の CPU の写し（マント・転がり草が読む。2〜3 フレーム遅れ）
    const LocalWind& Local() const { return m_Local; }

    // ---- SwarmSystem から呼ぶ ----
    // 表・枠取り・CPU の風源の buffer と読み戻しを作り、CS を読む（CS が無くても表が空のまま）
    bool Initialize(ID3D11Device* device);

    // 表を書く CS が読む物（SwarmSystem が持つ）
    struct DispatchInputs
    {
        ID3D11ShaderResourceView* enemies = nullptr;
        ID3D11ShaderResourceView* enemyStates = nullptr;
        ID3D11ShaderResourceView* enemyExtra = nullptr;
        ID3D11ShaderResourceView* areas = nullptr;
        ID3D11ShaderResourceView* areaStates = nullptr;
        float footY = 0.0f;       // 雑魚の中心 → 足元
        float hitRadius = 0.0f;   // 砂旋の当たりの半径
    };
    // 表を 0 に戻して書き直し、CPU へ写す（Flush の中、粒子の発射の後）
    void Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in, float dt);
    // 一番古い写しが読めたら LocalWind を更新（Flush の頭）
    void ReadBack(ID3D11DeviceContext* ctx);

private:
    std::shared_ptr<ComputeShader> m_CS;   // SwarmWindSourceCS
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_SourceBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_SourceUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_SourceSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_Count;   // RAW 4B（InterlockedAdd の枠取り）
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_CountUAV;
    // CPU の風源：毎フレーム生きている物を Swarm::WindSource にして DYNAMIC の buffer へ（CS の t3）
    std::vector<Burst> m_Bursts;
    std::vector<Swarm::WindSource> m_FrameSources;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_CpuBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_CpuSRV;
    // 表の読み戻し
    StagingRing m_Staging;
    LocalWind m_Local;

    uint32_t UploadCpuSources(ID3D11DeviceContext* ctx, float dt);   // 歳を進めて上げる。上げた数を返す
};
