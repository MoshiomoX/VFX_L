// ============================================================
// SwarmGroundMarks.h
// 地面の予告の印：点火した自爆兵の輪・隕石の落下点の輪・Boss / エリートの警告の輪（CPU が置く）・
// 突撃兵などの突進の帯。どれも地面に載せた板を半透明で描く（深度は読むだけ）。
// SwarmSystem が持ち、RenderOverlay の中で呼ぶ。
// ============================================================
#pragma once
#include "Swarm/SwarmWarnCircle.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>

struct SwarmDrawInputs;
class VertexShader;
class PixelShader;

class SwarmGroundMarks
{
public:
    // 印の色と太さ。色は straight alpha（シェーダーが premultiply する）
    struct Style
    {
        bool  enabled = true;
        float edgeWidth = 0.08f;  // 外周の太さ m
        float lift = 0.03f;       // 地面から浮かせる m（Z ファイト避け）
        DirectX::SimpleMath::Vector4 fill = { 0.90f, 0.12f, 0.08f, 0.35f };  // 育つ円盤
        DirectX::SimpleMath::Vector4 edge = { 0.95f, 0.15f, 0.10f, 0.85f };  // 外周
        DirectX::SimpleMath::Vector4 back = { 0.90f, 0.12f, 0.08f, 0.10f };  // 外周の内側でまだ育っていない所
    };

    // 点火した自爆兵の足元。外周 = 爆発半径、中の円盤が導火線に合わせて育ち、外周に届くと爆発
    Style bomberRing;
    // 隕石（DROP の弾）の落下点。外周 = 弾の hitArea の半径、円盤は落下に合わせて育つ。赤は敵の危険なので橙黄
    Style dropRing = { true, 0.08f, 0.03f,
        { 1.00f, 0.60f, 0.10f, 0.35f },
        { 1.00f, 0.78f, 0.25f, 0.85f },
        { 1.00f, 0.60f, 0.10f, 0.10f } };
    // Boss のスラムなど（SetWarnCircles）。自爆兵の輪より濃く、外周を太く
    Style warnRing = { true, 0.14f, 0.04f,
        { 0.95f, 0.08f, 0.05f, 0.45f },
        { 1.00f, 0.15f, 0.08f, 0.95f },
        { 0.85f, 0.06f, 0.04f, 0.14f } };
    // 突撃兵の溜めの間、足元から突進の向きへ。長さ = 突進の距離 + 体の半径。edgeWidth = 両脇の縁の太さ
    Style chargeLine = { true, 0.07f, 0.04f,
        { 1.00f, 0.22f, 0.06f, 0.42f },
        { 1.00f, 0.35f, 0.10f, 0.90f },
        { 0.90f, 0.12f, 0.05f, 0.14f } };

    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);

    // 今フレームの警告の輪を丸ごと差し替える（毎フレーム呼ぶ。数 0 で消える）
    void SetWarnCircles(const Swarm::WarnCircle* circles, int count);

    // 敵の一覧の長さ → 自爆兵の輪・突進の帯の数（一覧を作った直後に呼ぶ）
    void CopyCounts(const SwarmDrawInputs& in);

    // enemyLists = 今フレーム敵の一覧を作ったか（無ければ自爆兵の輪と突進の帯は描かない）
    void Render(const SwarmDrawInputs& in, bool enemyLists);

private:
    void RenderBomberRings(const SwarmDrawInputs& in);
    void RenderChargeLines(const SwarmDrawInputs& in);
    void RenderDropRings(const SwarmDrawInputs& in);
    void RenderWarnRings(const SwarmDrawInputs& in);

    ID3D11DeviceContext* m_Context = nullptr;

    // 自爆兵の輪: { 6 頂点, InstanceCount = 自爆兵の一覧の長さ, 0, 0 }。点火していない分は VS が捨てる
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_BomberRingArgs;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_DashBomberRingArgs;   // 同じ輪を突撃爆弾兵の一覧からもう一度
    std::shared_ptr<VertexShader> m_BomberRingVS;
    std::shared_ptr<PixelShader>  m_RingPS;         // 輪の PS（自爆兵・隕石・警告で共用。b0 の並びが同じ）

    // 隕石の輪: DrawInstanced(6, kMaxProjectiles)。DROP でない・死んだ弾は VS が捨てる
    std::shared_ptr<VertexShader> m_DropRingVS;

    // 警告の輪（CPU の WarnCircle を毎フレーム書く動的 buffer）
    Microsoft::WRL::ComPtr<ID3D11Buffer>             m_WarnCircleBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_WarnCircleSRV;
    int m_WarnCircleCount = 0;
    std::shared_ptr<VertexShader> m_WarnRingVS;

    // 突進の帯: { 24 区間 x 6 頂点, InstanceCount = 一覧の長さ, 0, 0 }。
    // 突撃兵・鎖の番人（投げの溜め）・ガーゴイル（急降下の溜め）の一覧から同じ帯を描く
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_ChargeLineArgs;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_WardenLineArgs;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_GargoyleLineArgs;
    std::shared_ptr<VertexShader> m_ChargeLineVS;
    std::shared_ptr<PixelShader>  m_ChargeLinePS;

    // 印の b0（Shader/Swarm/SwarmGroundMarkCB.hlsli。row_major なので Transpose しない）
    struct GroundMarkCB
    {
        DirectX::SimpleMath::Matrix view;
        DirectX::SimpleMath::Matrix proj;
        DirectX::SimpleMath::Vector4 fill;
        DirectX::SimpleMath::Vector4 edge;
        DirectX::SimpleMath::Vector4 back;
        float edgeWidth, lift, _pad[2];
    };
    static_assert(sizeof(GroundMarkCB) == 192, "GroundMarkCB layout mismatch");
    static GroundMarkCB MakeCB(const SwarmDrawInputs& in, const Style& s);
    // 地面の板を描く前の共通の状態（頂点 buffer 無し・AlphaBlend・深度は読むだけ・両面）
    void BeginGroundPass();
};
