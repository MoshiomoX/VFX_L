// ============================================================
// SwarmCorpses.h
// 死んだ敵の砕け散り（ブロックが砕けて飛び散る）。
//   1) SwarmCorpseTrackCS：敵の槽毎に「前フレームは生きていて今は死んでいる」を見つけ、最後の位置・向き・種類を
//      尸の環（Swarm::kMaxCorpses 枠）へ書き、足元に土煙の範囲を出す
//   2) SwarmCorpseListCS / List2CS / List3CS：まだ砕けている物を見た目毎の一覧へ（UAV が 8 本までなので 3 本に分けた）
//      → submesh 毎の間接引数の InstanceCount
//   3) SwarmCorpseVS：雑魚と同じ網・同じ PS で、部品毎に (seed, 経過時間) の式で飛び散らせて描く（状態は持たない）
// 網・材質・部品の付け根・皮と飾り（SwarmListLooks）は SwarmSystem が持ち、毎回渡す。
// ゲーム側は SwarmSystem::Corpses() から使う。
// ============================================================
#pragma once
#include "Swarm/SwarmCBs.h"
#include "Swarm/SwarmKindCB.h"
#include "Swarm/SwarmEnemyTypes.h"
#include <SimpleMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <vector>

class ComputeShader;
class VertexShader;
class PixelShader;
class Material;
class Model;
class SwarmListLooks;

class SwarmCorpses
{
public:
    // 部品（頭・胴・腕・脚）がプレイヤーから離れる向きへ飛び、回りながら 1 回跳ねて、life 秒で縮んで消える。
    // 足元に土煙（範囲 MobDeath、威力 0 の見た目だけ。deathArea は MobSpawner::Init が名前で引く）
    struct Style
    {
        bool  enabled = true;
        float life = 0.9f;          // 秒
        float gravity = 18.0f;      // m/s^2（重力 25 より軽くして少し長く宙に）
        float fling = 3.5f;         // プレイヤーから離れる向きの初速 m/s
        float up = 4.5f;            // 上向きの初速 m/s
        float spin = 9.0f;          // 回転 rad/s（着地後は 1/3）
        float bounce = 0.35f;       // 着地で残る速さの割合
        float flash = 3.0f;         // 死んだ瞬間の明るさ（頂点色の倍率。1 を超えると bloom）
        float flashTime = 0.08f;    // その明るさが戻るまで 秒
        float shrinkStart = 0.55f;  // life のこの割合から縮み始める
        uint32_t deathArea = 0;     // 土煙の AreaDef。0 = 出さない
    };
    Style style;

    // ---- SwarmSystem から呼ぶ ----
    // 前の生死・尸の環・通し番号（全部 0 = 空きで始める）
    bool CreateBuffers(ID3D11Device* device, ID3D11DeviceContext* ctx);
    // CS と VS を読む（無くても砕けないだけ）
    void LoadShaders(ID3D11Device* device);
    // 見た目毎の砕け中の一覧と submesh 毎の間接引数（敵の網を作った後）
    bool CreateDrawLists(ID3D11Device* device, const Model& enemyModel);
    void ClearDrawArgs();   // 間接引数を捨てる = 描かない
    // 全消しの時：「前は生きていた」を消す（全員が一度に砕け散らないように）
    void ClearPrevAlive(ID3D11DeviceContext* ctx);

    // 追跡と一覧作りに使う物（SwarmSystem が持つ）
    struct DispatchInputs
    {
        Swarm::FrameCB* frame = nullptr;   // プレイヤーの位置（飛ばす向き）・槽の数
        Swarm::KindCB* kind = nullptr;     // ガーゴイルの飛ぶ高さ（空中で死んでも地面から砕ける）
        ID3D11ShaderResourceView* enemies = nullptr;
        ID3D11ShaderResourceView* enemyStates = nullptr;
        ID3D11ShaderResourceView* enemyExtra = nullptr;
        ID3D11ShaderResourceView* areaDefs = nullptr;
        ID3D11UnorderedAccessView* areas = nullptr;        // 土煙の範囲を出す
        ID3D11UnorderedAccessView* areaStates = nullptr;
        ID3D11UnorderedAccessView* enemyEvents = nullptr;  // スプリッター・呪いの鎧（1 回目）が死んだ所
        SwarmListLooks* looks = nullptr;                   // 飾りの InstanceCount も一緒に
        float clock = 0.0f;
    };
    // このフレームの固定ステップで死んだ物を環へ書き、描く一覧を作る（Flush の後ろの方）
    void Dispatch(ID3D11DeviceContext* ctx, const DispatchInputs& in);

    // 描くのに使う物（雑魚と同じ網・材質・PS）
    struct RenderInputs
    {
        DirectX::SimpleMath::Matrix view;
        DirectX::SimpleMath::Matrix proj;
        Swarm::AICB* ai = nullptr;          // 体の大きさ
        Swarm::KindCB* kind = nullptr;      // エリート・Boss の倍率、幽霊の見た目
        Material* material = nullptr;
        Model* model = nullptr;
        PixelShader* ps = nullptr;
        SwarmListLooks* looks = nullptr;    // 種類毎の皮・体を描かない敵・部品に付いた飾り
        const DirectX::SimpleMath::Vector4* pivots = nullptr;   // 部品の付け根 8 つ
        float clock = 0.0f;
    };
    // 生きている敵の後、オーブの前（ステンシル無し）
    void Render(ID3D11DeviceContext* ctx, const RenderInputs& in);

private:
    void DispatchLists(ID3D11DeviceContext* ctx, void* listCB);

    // prevAlive : 槽毎の前フレームの生死（R32_UINT）
    // corpses   : 環。corpseHead の [0] = 今までに書いた数（RAW）
    // 一覧      : 見た目毎の砕け中の環の番号（append）
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_PrevAliveBuffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_PrevAliveUAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_PrevAliveSRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_Buffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_UAV;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_SRV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_Head;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_HeadUAV;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_ListBuffer[Swarm::kEnemyKinds];
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_ListUAV[Swarm::kEnemyKinds];   // APPEND
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_ListSRV[Swarm::kEnemyKinds];
    std::vector<Microsoft::WRL::ComPtr<ID3D11Buffer>> m_DrawArgs[Swarm::kEnemyKinds];  // submesh 毎

    std::shared_ptr<ComputeShader> m_TrackCS;
    std::shared_ptr<ComputeShader> m_ListCS;    // 雑魚・自爆兵・幽霊・スプリッター・重装兵・突撃兵・盾兵・砂潜り
    std::shared_ptr<ComputeShader> m_List2CS;   // Boss・砂嵐の術師・突撃爆弾兵・遺跡の敵
    std::shared_ptr<ComputeShader> m_List3CS;   // 面の固定エリート A / B
    std::shared_ptr<VertexShader>  m_VS;
};
