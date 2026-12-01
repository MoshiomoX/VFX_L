// ============================================================
// SwarmSystemReadback.cpp
// counter の読み戻し（被弾・経験値の取り出し）と、写しの発行、デバッグ用の全体読み戻し。
// counter 以外の読み戻しの中身は SwarmReadback.cpp。
// ============================================================
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmReadback.h"

using namespace DirectX::SimpleMath;
using Microsoft::WRL::ComPtr;

// ============================================================
// counter の写しを発行（待たない）
// ============================================================
void SwarmSystem::RequestReadback()
{
    m_CounterStaging.Copy(m_Context, m_CounterBuffer.Get());
    // counter 以外（誘発・敵の出来事・ダメージの数字の環、吸血、一番近い敵、被弾の向き、生まれた範囲）も同じ時に写す
    SwarmReadback::FrameSources src;
    src.trigger = m_TriggerBuffer.Get();
    src.enemyEvents = m_EnemyEventBuffer.Get();
    src.damageTexts = m_DamageTextBuffer.Get();
    src.lifesteal = m_LifestealBuffer.Get();
    src.nearestTarget = m_NearestTargetBuffer.Get();
    src.playerHits = m_PlayerHitBuffer.Get();
    src.areaBirths = m_AreaBirthBuffer.Get();
    m_Readback->CopyFrame(m_Context, src);
}

// ============================================================
// プレイヤーの被弾を取り出す（取ったら 0 に戻す）
// ============================================================
float SwarmSystem::ConsumePlayerDamage()
{
    const float d = m_PendingPlayerDamage;
    m_PendingPlayerDamage = 0.0f;
    return d;
}
// ============================================================
// 取得した経験値を取り出す（取ったら 0 に戻す）
// ============================================================
float SwarmSystem::ConsumeExp()
{
    const float e = m_PendingExp;
    m_PendingExp = 0.0f;
    return e;
}

// ============================================================
// TEMP-TEST: 敵の池と状態を丸ごと読み戻す（staging を作って CopyResource → Map。GPU を待つので自動テストだけ）
// ============================================================
bool SwarmSystem::DebugReadEnemies(std::vector<Swarm::Enemy>& outEnemies, std::vector<uint32_t>& outStates,
    std::vector<Swarm::EnemyExtra>* outExtras, std::vector<DirectX::SimpleMath::Vector4>* outStatus)
{
    if (!m_Device || !m_Context || !m_EnemyBuffer || !m_EnemyStateBuffer) return false;

    auto readback = [&](ID3D11Buffer* src, UINT bytes, void* dst) -> bool
        {
            D3D11_BUFFER_DESC sd = {};
            sd.ByteWidth = bytes;
            sd.Usage = D3D11_USAGE_STAGING;
            sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Buffer> staging;
            if (FAILED(m_Device->CreateBuffer(&sd, nullptr, &staging))) return false;
            m_Context->CopyResource(staging.Get(), src);
            D3D11_MAPPED_SUBRESOURCE m = {};
            if (FAILED(m_Context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
            memcpy(dst, m.pData, bytes);
            m_Context->Unmap(staging.Get(), 0);
            return true;
        };

    outEnemies.resize(Swarm::kMaxEnemies);
    outStates.resize(Swarm::kMaxEnemies);
    if (!readback(m_EnemyBuffer.Get(), (UINT)(sizeof(Swarm::Enemy) * Swarm::kMaxEnemies), outEnemies.data())) return false;
    if (!readback(m_EnemyStateBuffer.Get(), (UINT)(sizeof(uint32_t) * Swarm::kMaxEnemies), outStates.data())) return false;
    // 種類（並行バッファ）。無ければ空のまま（呼ぶ側は全部雑魚として扱う）
    if (outExtras && m_EnemyExtraBuffer)
    {
        outExtras->resize(Swarm::kMaxEnemies);
        if (!readback(m_EnemyExtraBuffer.Get(), (UINT)(sizeof(Swarm::EnemyExtra) * Swarm::kMaxEnemies), outExtras->data()))
            outExtras->clear();
    }
    // 減速・凍結（enemyStatus、float4）
    if (outStatus && m_EnemyStatusBuffer)
    {
        outStatus->resize(Swarm::kMaxEnemies);
        if (!readback(m_EnemyStatusBuffer.Get(), (UINT)(sizeof(float) * 4 * Swarm::kMaxEnemies), outStatus->data()))
            outStatus->clear();
    }
    return true;
}
