// ============================================================
// SwarmListLooks.h
// 描画リスト毎の皮（albedo）と飾り。
// 面の Boss は自分の描画リスト（kDrawListBoss）、遺跡の敵・エリートもそれぞれのリストで、
// 体を描いた直後に飾り（兜・翼・頭巾・鎖など）を同じ VS で描く。砕け散りの時は飾りも部品と一緒に飛ぶ。
// SwarmSystem が持ち、体を描く所（RenderOpaque / RenderCorpses）から呼ぶ。
// ============================================================
#pragma once
#include "Swarm/SwarmDecoration.h"
#include "Swarm/SwarmEnemyDrawCBs.h"
#include "Swarm/SwarmEnemyTypes.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <vector>

class Texture;
class VertexShader;
class PixelShader;

class SwarmListLooks
{
public:
    void Initialize(ID3D11Device* device) { m_Device = device; }

    // そのリストの皮と飾りを入れ替える。albedo = null は雑魚の皮のまま。
    // hideBody = ブロック人の体を描かない（砕け散りも）：部品を骨にして飾りだけで組む敵（大サソリなど）
    void Set(uint32_t list, std::shared_ptr<Texture> albedo, std::vector<Swarm::BossDecoration> decorations, bool hideBody = false);
    void SetBoss(std::shared_ptr<Texture> albedo, std::vector<Swarm::BossDecoration> decorations, bool hideBody = false)
    {
        Set(Swarm::kDrawListBoss, std::move(albedo), std::move(decorations), hideBody);
    }
    // 皮だけ替える（雑魚の種類毎の皮。飾りはそのまま）
    void SetAlbedo(uint32_t list, std::shared_ptr<Texture> albedo);

    Texture* Albedo(uint32_t list) const;      // null = 雑魚の材質の物
    bool HideBody(uint32_t list) const { return list < Swarm::kEnemyKinds && m_HideBody[list]; }

    // 一覧の長さ → 飾りの InstanceCount（生きている一覧 / 砕け中の一覧）
    void CopyCounts(ID3D11DeviceContext* ctx, const Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> (&kindLists)[Swarm::kEnemyKinds]);
    void CopyCorpseCounts(ID3D11DeviceContext* ctx, const Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> (&corpseLists)[Swarm::kEnemyKinds]);

    // そのリストの体の直後。VS・SRV は体の物がそのまま bind されている前提で、PS の t0 だけ白に替え、b4 を飾り毎に書く
    void Render(ID3D11DeviceContext* ctx, uint32_t list, VertexShader& enemyVS, PixelShader& enemyPS, Swarm::EnemyAnimCB& anim);
    // そのリストの砕け散りの直後（SwarmCorpseVS が bind されたまま）
    void RenderCorpse(ID3D11DeviceContext* ctx, uint32_t list, VertexShader& corpseVS, PixelShader& enemyPS, Swarm::CorpseCB& ccb);

private:
    using ArgsList = std::vector<std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>>>;   // 飾り毎・submesh 毎の間接引数

    ID3D11Device* m_Device = nullptr;
    std::shared_ptr<Texture> m_Albedo[Swarm::kEnemyKinds];
    std::vector<Swarm::BossDecoration> m_Decos[Swarm::kEnemyKinds];
    bool m_HideBody[Swarm::kEnemyKinds] = {};
    // 間接引数は生きている一覧用と砕け中の一覧用の 2 組（InstanceCount はそのリストの一覧から）
    ArgsList m_Args[Swarm::kEnemyKinds];
    ArgsList m_CorpseArgs[Swarm::kEnemyKinds];
    std::shared_ptr<Texture> m_White;   // 飾りは頂点色だけで塗るので t0 は白
};
