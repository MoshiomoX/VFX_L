// ============================================================
// SwarmKindProps.h
// 特定の種類の敵に付けて描くモデル：盾兵の盾・トゲ玉の体・砂潜りの砂の山・凍った敵の氷。
// どれも敵の一覧から間接描画（数 = 一覧の長さ）。PS は雑魚と同じ（白テクスチャ × 頂点色）。
// SwarmSystem が持ち、RenderOpaque の中で呼ぶ（盾・トゲ玉・砂山は雑魚の直後、氷は不透明物の最後）。
// ============================================================
#pragma once
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <vector>

struct SwarmDrawInputs;
class VertexShader;
class PixelShader;
class Material;
class Model;

class SwarmKindProps
{
public:
    // 盾兵の盾（エフェクトのモデル dun01.FBX を身体の前に）
    struct ShieldLookStyle
    {
        bool  enabled = true;
        float height = 1.15f;     // 盾の高さ m（体格 1 の時）
        DirectX::SimpleMath::Vector3 hold = { -0.08f, 0.80f, 0.52f };   // 盾の中心: 右 / 足元から上 / 前 m
        float yawDeg = 0.0f;      // モデルの向きを回す（飾りの面を前へ）
        float bob = 0.04f;        // 歩く時の上下 m
        DirectX::SimpleMath::Vector4 tint = { 0.42f, 0.48f, 0.60f, 1.0f };   // 鋼の青灰（linear）
    };
    ShieldLookStyle shieldLook;

    // トゲ玉の体（コードで作った球 + トゲ。SwarmSpikeBallVS）
    struct SpikeBallLookStyle
    {
        bool  enabled = true;
        float radius = 0.6f;      // 体格 1 の時の球の半径 m（トゲは別に +45%）。中心 = 足元 + これ
        float rollRate = 1.0f;    // 転がる速さの倍率（1 = 進んだ距離どおり）
        DirectX::SimpleMath::Vector4 tint = { 1.0f, 1.0f, 1.0f, 1.0f };   // 頂点色（砂色の球 + 褐色のトゲ）に掛ける
    };
    SpikeBallLookStyle spikeBallLook;

    // 砂潜りの砂の山（コードで作った球を潰した物。SwarmMoundVS）
    struct MoundLookStyle
    {
        bool  enabled = true;
        float radius = 1.0f;      // 体格 1 の時の半径 m（草原の草に埋もれないよう大きめ）
        float height = 0.45f;     // 盛り上がりの高さ m
        float bob = 0.05f;        // 進んでいる時の上下 m
        DirectX::SimpleMath::Vector4 tint = { 1.0f, 1.0f, 1.0f, 1.0f };   // 頂点色（砂色）に掛ける
    };
    MoundLookStyle moundLook;

    // 凍った敵の氷（エフェクトのモデル bingci_02.FBX を足元に前後 2 つ）
    struct IceLookStyle
    {
        bool  enabled = true;
        float height = 1.25f;     // 氷の塊の高さ m（体格 1 の時）
        float spread = 0.22f;     // 体の中心から塊までの距離 m
        float sink = 0.1f;        // 足元より下へ埋める m
        DirectX::SimpleMath::Vector4 color = { 0.55f, 0.85f, 1.30f, 1.0f };   // linear（1 を超えると bloom）
        float alpha = 0.55f;      // 透け具合（premultiplied の alpha blend）
    };
    IceLookStyle iceLook;

    // enemyPS = 雑魚の PS（Shader/PS.hlsl）。全部読めた時だけ true（読めなかった物は描かないだけ）
    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context, std::shared_ptr<PixelShader> enemyPS);

    // 敵の一覧の長さ → 各モデルの数（一覧を作った直後に呼ぶ）
    void CopyCounts(const SwarmDrawInputs& in);

    // 盾 → トゲ玉 → 砂山（雑魚と同じステンシルのまま = 赤い陣営の縁取りが回る）
    void RenderBodies(const SwarmDrawInputs& in);
    // 凍った敵の氷（半透明。深度は読むだけなので不透明物の最後）
    void RenderIce(const SwarmDrawInputs& in);

private:
    void RenderShields(const SwarmDrawInputs& in);
    void RenderSpikeBalls(const SwarmDrawInputs& in);
    void RenderMounds(const SwarmDrawInputs& in);

    ID3D11DeviceContext* m_Context = nullptr;

    // 1 つのモデルを描く道具（VS・材質・モデル・submesh 毎の間接引数）
    struct Prop
    {
        std::shared_ptr<VertexShader> vs;
        std::shared_ptr<Material>     material;
        std::shared_ptr<Model>        model;
        std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>> drawArgs;   // submesh 毎 { IndexCount, InstanceCount, 0, 0, 0 }
        bool Ready() const { return material && model && !drawArgs.empty(); }
    };
    Prop m_Shield;      // InstanceCount = 盾兵の一覧
    Prop m_SpikeBall;   // = トゲ玉の一覧（PrimitiveBuilder::CreateSpikeBall、半径 1）
    Prop m_Mound;       // = 砂潜りの一覧（PrimitiveBuilder::CreateSphere、半径 1）
    Prop m_Ice;         // = 生きている敵の一覧（凍っていない槽は VS が畳む）
    bool MakeProp(ID3D11Device* device, Prop& p, const std::shared_ptr<PixelShader>& ps);
    void CopyCounts(Prop& p, ID3D11UnorderedAccessView* list);
    void Draw(Prop& p);

    // 敵に付けて描くメッシュの b4（Shader/Swarm/SwarmPropMeshCB.hlsli）。
    // 各フィールドの使い方は描くものごとに違う（表は hlsli 側）
    struct PropMeshCB
    {
        DirectX::SimpleMath::Vector3 anchor;   // モデル座標でこの点を hold に置く
        float scale;                           // モデルの単位 → m
        DirectX::SimpleMath::Vector3 hold;
        float yaw;
        DirectX::SimpleMath::Vector4 tint;
        float param;                           // 盾 / 砂山 = 歩く時の上下の揺れ m、氷 = 0 前の塊 / 1 後ろの塊
        float alpha, _pad[2];                  // alpha は氷だけ
    };
    static_assert(sizeof(PropMeshCB) == 64, "PropMeshCB layout mismatch");
};
