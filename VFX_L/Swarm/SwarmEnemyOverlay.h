// ============================================================
// SwarmEnemyOverlay.h
// 雑魚に重ねて描く物：頭上の HP バーと足元の丸い影。
// どちらも生きている雑魚 1 体につき 1 枚の板（数は生きている敵の一覧の長さ）。深度は読むだけ。
// SwarmSystem が持ち、RenderOverlay の中で呼ぶ（影は雑魚の直後、HP バーは一番最後）。
// ============================================================
#pragma once
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>

struct SwarmDrawInputs;
class VertexShader;
class PixelShader;

class SwarmEnemyOverlay
{
public:
    // 頭上の HP バー。大きさは世界の寸法（遠いほど小さい。モデルと同じ比率）。全員に常に出す
    struct HpBarStyle
    {
        bool  enabled = true;
        float width = 0.9f;       // m
        float height = 0.1f;      // m
        float offset = 1.0f;      // 位置（カプセルの中心）から上へ m。雑魚は高さ 1.6m（頭頂 +0.7）
        float border = 0.015f;    // 縁の太さ m
        DirectX::SimpleMath::Vector4 fill = { 0.85f, 0.20f, 0.20f, 1.0f };   // HUD の HP と同じ赤
        DirectX::SimpleMath::Vector4 back = { 0.08f, 0.08f, 0.10f, 0.75f };  // 減った分
        DirectX::SimpleMath::Vector4 edge = { 0.0f, 0.0f, 0.0f, 0.9f };
    };
    HpBarStyle hpBar;

    // 足元の丸い影。雑魚は太陽のシャドウマップに入れないので、代わりに地面を丸く暗くする。
    // 板の四隅はそれぞれ高さ場に載せる（高台の坂でも地面に沿う）
    struct BlobShadowStyle
    {
        bool  enabled = true;
        float radius = 0.65f;     // m（体の幅 0.5m より少し大きく。真下は体に隠れる）
        float strength = 0.6f;    // 中心の暗さ 0..1
        float softness = 0.6f;    // 半径のうち外側の何割でぼかすか
        float lift = 0.03f;       // 地面から浮かせる m（Z ファイト避け）
        float clamp = 0.3f;       // 四隅の高さを足元から何 m までに抑えるか（崖の縁で板が伸びない）
    };
    BlobShadowStyle blobShadow;

    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);

    // 生きている敵の一覧の長さ → 板の数（一覧を作った直後に呼ぶ）
    void CopyCounts(const SwarmDrawInputs& in);

    void RenderBlobShadows(const SwarmDrawInputs& in);
    void RenderHpBars(const SwarmDrawInputs& in);

private:
    ID3D11DeviceContext* m_Context = nullptr;

    // 影と HP バーで共用: DrawInstancedIndirect { 6 頂点, InstanceCount = 生きている数, 0, 0 }
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Args;
    std::shared_ptr<VertexShader> m_HpBarVS;
    std::shared_ptr<PixelShader>  m_HpBarPS;
    std::shared_ptr<VertexShader> m_BlobShadowVS;
    std::shared_ptr<PixelShader>  m_BlobShadowPS;

    // SwarmEnemyHpBarVS / PS の b0（row_major なので Transpose しない）
    struct HpBarCB
    {
        DirectX::SimpleMath::Matrix view;
        DirectX::SimpleMath::Matrix proj;
        float width, height, offset, border;
        DirectX::SimpleMath::Vector4 fill;
        DirectX::SimpleMath::Vector4 back;
        DirectX::SimpleMath::Vector4 edge;
    };
    static_assert(sizeof(HpBarCB) == 192, "HpBarCB layout mismatch");
    // SwarmBlobShadowVS / PS の b0（row_major なので Transpose しない）
    struct BlobShadowCB
    {
        DirectX::SimpleMath::Matrix view;
        DirectX::SimpleMath::Matrix proj;
        float radius, strength, lift, softness;
        float clamp, _pad[3];
    };
    static_assert(sizeof(BlobShadowCB) == 160, "BlobShadowCB layout mismatch");

    // 板を描く前の共通の状態（頂点 buffer 無し・AlphaBlend・深度は読むだけ・両面）
    void BeginPass();
};
