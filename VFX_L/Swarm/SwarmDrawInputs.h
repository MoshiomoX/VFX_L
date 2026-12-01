// ============================================================
// SwarmDrawInputs.h
// SwarmSystem の描画に付く部品（地面の印・HP バーと足元の影・敵の小物）が借りる GPU 資源の束。
// SwarmSystem が描く直前に MakeDrawInputs で作って渡す。持ち主は SwarmSystem で、部品側は保持しない。
// ============================================================
#pragma once
#include "Swarm/SwarmCBs.h"
#include "Swarm/SwarmKindCB.h"
#include "Swarm/SwarmEnemyTypes.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>

struct SwarmDrawInputs
{
    ID3D11DeviceContext* context = nullptr;
    DirectX::SimpleMath::Matrix view;
    DirectX::SimpleMath::Matrix proj;

    // 毎フレームの CB の写し（格子・AI・敵の種類ごと）。読むだけ（WriteBuffer が void* を取るので const を付けない）
    Swarm::FrameCB* frame = nullptr;
    Swarm::AICB*    ai = nullptr;
    Swarm::KindCB*  kind = nullptr;

    // 敵の槽ごとの buffer
    ID3D11ShaderResourceView* enemies = nullptr;
    ID3D11ShaderResourceView* enemyStates = nullptr;
    ID3D11ShaderResourceView* enemyExtra = nullptr;
    ID3D11ShaderResourceView* enemyStatus = nullptr;
    ID3D11ShaderResourceView* enemyRoll = nullptr;
    ID3D11ShaderResourceView* enemyMaxHp = nullptr;

    // 描画の一覧（CompactCS / KindListCS が作る）。UAV は一覧の長さを間接引数へ写す用
    ID3D11ShaderResourceView*  aliveList = nullptr;
    ID3D11UnorderedAccessView* aliveListUAV = nullptr;
    ID3D11ShaderResourceView*  kindLists[Swarm::kEnemyKinds] = {};
    ID3D11UnorderedAccessView* kindListUAVs[Swarm::kEnemyKinds] = {};
    ID3D11ShaderResourceView*  spikeBallList = nullptr;
    ID3D11UnorderedAccessView* spikeBallListUAV = nullptr;

    // 地形（高さ場）と凍った池（どちらも null のことがある）
    ID3D11ShaderResourceView* heights = nullptr;
    ID3D11ShaderResourceView* iceMap = nullptr;
    ID3D11ShaderResourceView* pondTop = nullptr;

    // 弾（隕石の落下点の輪）
    ID3D11ShaderResourceView* projectiles = nullptr;
    ID3D11ShaderResourceView* projStates = nullptr;
    ID3D11ShaderResourceView* paths = nullptr;
    ID3D11ShaderResourceView* motions = nullptr;
    ID3D11ShaderResourceView* areaDefs = nullptr;
};

namespace Swarm
{
    // 間接描画の引数 buffer（DrawInstancedIndirect は 4 uint、DrawIndexedInstancedIndirect は 5 uint）。
    // InstanceCount（2 番目）は毎フレーム CopyStructureCount で一覧の長さに上書きする
    inline Microsoft::WRL::ComPtr<ID3D11Buffer> CreateDrawArgs(ID3D11Device* device, const uint32_t* init, UINT count)
    {
        D3D11_BUFFER_DESC desc = {};
        desc.ByteWidth = sizeof(uint32_t) * count;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
        D3D11_SUBRESOURCE_DATA sd = {};
        sd.pSysMem = init;
        Microsoft::WRL::ComPtr<ID3D11Buffer> args;
        if (FAILED(device->CreateBuffer(&desc, &sd, &args))) return nullptr;
        return args;
    }

    // 一覧の長さ → 間接引数の InstanceCount（4 バイト目）
    inline void CopyInstanceCount(ID3D11DeviceContext* ctx, ID3D11Buffer* args, ID3D11UnorderedAccessView* list)
    {
        if (args && list) ctx->CopyStructureCount(args, sizeof(uint32_t) * 1, list);
    }
}
