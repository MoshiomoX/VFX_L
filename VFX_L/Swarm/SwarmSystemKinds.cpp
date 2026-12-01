// ============================================================
// SwarmSystemKinds.cpp
// 種類ごとの描画リスト（突撃兵・盾兵・トゲ玉・砂潜り・術師・突撃爆弾兵・Boss）と、種類に付く物の読み込み。
//   ・SwarmEnemyCompactCS は UAV が埋まっているので、SwarmEnemyKindListCS が CompactCS の直後に別に作る
//   ・一覧から描く小物（盾・トゲ玉・砂山・氷）は SwarmKindProps、突進の帯は SwarmGroundMarks
// 動き（溜め・突進・凍結）と当たり（盾の装甲）は CS 側（SwarmEnemyAICS / SwarmHitCS / SwarmAreaDamageCS / SwarmContactCS）
// ============================================================
#include "Swarm/SwarmSystem.h"
#include "Swarm/SwarmReadback.h"
#include "Swarm/SwarmKindProps.h"
#include "Graphics/Shader/ComputeShader.h"
#include "Graphics/Shader/ShaderPath.h"
#include "Graphics/Shader/PixelShader.h"

namespace
{
    std::shared_ptr<ComputeShader> LoadCS(ID3D11Device* device, const wchar_t* path, const char* name)
    {
        auto s = std::make_shared<ComputeShader>();
        const HRESULT hr = ShaderPath::Load(s.get(), device, path);
        std::cout << "[SwarmSystem] " << name << ": " << (SUCCEEDED(hr) ? "OK" : "FAILED") << std::endl;
        return SUCCEEDED(hr) ? s : nullptr;
    }
}

// ============================================================
// 読み込み（LoadShaders の最後、雑魚のモデル・描画リストの後）
// ============================================================
bool SwarmSystem::LoadKindAssets(ID3D11Device* device)
{
    m_KindListCS = LoadCS(device, L"Shader/Swarm/SwarmEnemyKindListCS.hlsl", "EnemyKindListCS");
    // 盾・氷・トゲ玉・砂山（雑魚の PS で描く）
    const bool props = m_KindProps->Initialize(device, m_Context, m_EnemyPS);
    LoadRuinsAssets(device);   // 遺跡の敵の一覧 CS（無くても遺跡の敵が雑魚の一覧に入らないだけ）
    LoadEliteAssets(device);   // 面の固定エリートの砕け中の一覧・様子のリードバック
    return m_KindListCS && props;
}

// ============================================================
// 突撃兵・盾兵の描画リスト（RenderOpaque の CompactCS の直後）
// ============================================================
void SwarmSystem::DispatchKindLists()
{
    if (!m_KindListCS) return;
    m_KindListCS->WriteBuffer(m_Context, 0, &m_CachedFrameCB);
    m_KindListCS->Bind(m_Context);
    m_KindListCS->SetSRV(m_Context, "enemyStates", m_EnemyStateSRV.Get());
    m_KindListCS->SetSRV(m_Context, "enemyExtra", m_EnemyExtraSRV.Get());
    // initialCount = 0 で bind → append の数が 0 に戻る
    m_KindListCS->SetUAV(m_Context, "chargerList", m_KindListUAV[Swarm::kDrawListCharger].Get(), 0);
    m_KindListCS->SetUAV(m_Context, "shieldList", m_KindListUAV[Swarm::kDrawListShield].Get(), 0);
    m_KindListCS->SetUAV(m_Context, "spikeBallList", m_SpikeBallListUAV.Get(), 0);   // トゲ玉
    m_KindListCS->SetUAV(m_Context, "burrowerList", m_KindListUAV[Swarm::kDrawListBurrower].Get(), 0);   // 砂潜り
    m_KindListCS->SetUAV(m_Context, "sandMageList", m_KindListUAV[Swarm::kDrawListSandMage].Get(), 0);   // 砂嵐の術師
    // u5 は空き（砂旋は何も描かない）
    m_KindListCS->SetUAV(m_Context, "dashBomberList", m_KindListUAV[Swarm::kDrawListDashBomber].Get(), 0);   // 突撃爆弾兵
    m_KindListCS->SetUAV(m_Context, "bossList", m_KindListUAV[Swarm::kDrawListBoss].Get(), 0);   // 面の Boss（自分の皮 + 飾り）
    m_KindListCS->BindUAVs(m_Context);
    m_Context->Dispatch((Swarm::kMaxEnemies + 255) / 256, 1, 1);
    m_KindListCS->UnbindSRVs(m_Context);
    m_KindListCS->UnbindUAVs(m_Context);
    ClearEliteInfo();
    DispatchKindLists2();   // 遺跡の敵（この pass の UAV は 8 本で満杯なので別の CS）
    m_Readback->CopyEliteInfo(m_Context, m_EliteInfoBuffer.Get());   // 面の固定エリートの様子（KindList2CS が書く）
}
