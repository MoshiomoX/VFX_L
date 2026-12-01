// ============================================================
// AreaProfile.h
// 範囲攻撃（爆発・法環）のデータ。投射物エディタの Area ページで作って
// json に保存し、ゲーム本体は名前で引く。ProjectileProfile と同じ作り。
//
// 単発と持続は底では同じ物（SwarmSystem の Area）：
//   OneShot : 出た瞬間に 1 回だけダメージ。duration は「見た目が出終わるまで残す秒数」
//   Lasting : duration の間、tickInterval ごとにダメージ
//
// 使われ方は二つ：
//   1) 範囲型のアイテム（AreaItemDef::profile）… 武器が標的の足元かプレイヤーの位置に出す。
//      見た目は CPU 側で VFX を再生する（Mesh entry も使える）
//   2) 投射物プロファイルの hitArea … 弾が命中した場所に GPU が自分で出す。
//      位置を知っているのが GPU だけなので、見た目は粒子のみ（VFXDatabase に登録した VFX）
//
// 添字 = GPU の雛形表（Swarm::AreaDef）の番号。0 番は常に「無し」
// ============================================================
#pragma once
#include "Swarm/SwarmAreaTypes.h"
#include "Swarm/SwarmReadbackTypes.h"
#include "VFX_Editor/VFXIdFwd.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

class SwarmVFXTable;

struct AreaProfile
{
    enum class Kind : int
    {
        OneShot = 0,   // 爆発
        Lasting = 1,   // 法環・燃える地面
        Beam = 2,      // 光線：プレイヤーの手から length m のカプセル。duration の間 tickInterval ごとにダメージ。
                       // 判定は GPU のカプセル型範囲（Swarm::kAreaCapsule）、起点は毎フレームプレイヤーに付く。見た目は VFX の Beam entry
        Roam = 3,      // 動く持続範囲（竜巻）：出た所から roamSpeed m/s で敵の方へ進む。duration の間、
                       // WeaponSystem が今の位置に短い範囲を出し続ける（引き寄せ・減速は毎回、威力は tickInterval ごと）。見た目は CPU の VFX が付いて動く
        Detonate = 4,  // 一斉起爆：空中の自分の弾を全部消し、それぞれの場所にこの範囲を 1 回出す（爆発と同じく tick 1 回）
        Blades = 5,    // 回る剣（魔剣の輪・回旋斬）：プレイヤーの周りを bladeCount 本の剣が spinSpeed 度/秒で回る。
                       // radius = 剣先までの距離、duration = 回っている秒。剣が通った所に毎フレーム小さな範囲を出し、
                       // 1 体の敵は 1 回の通過で 1 回だけ当たる（Swarm::kAreaExtraBlade）。見た目は BladeField
        Bats = 6,      // 蝙蝠（吸血コウモリ）：batCount 匹が不規則に飛んで一番近い敵へ。噛んだ所に radius の範囲を 1 回出し、
                       // プレイヤーの所へ戻って噛んだ威力 × batHeal を HP に返す。duration = 1 匹の最長の寿命。見た目は BatField
    };

    std::string name = "NewArea";
    Kind  kind = Kind::OneShot;

    float radius = 3.0f;
    float halfHeight = 1.5f;       // 中心からの上下の厚み
    float damage = 20.0f;          // 1 回（1 tick）あたり
    float duration = 0.35f;        // OneShot: 残す秒数 / Lasting: 持続秒数
    float tickInterval = 0.25f;    // Lasting のみ
    bool  followCaster = false;    // プレイヤーの位置に出した時、プレイヤーに付いて動く
    bool  stun = true;             // ダメージで被弾硬直を入れる（法環で入れると敵が固まり続けるので注意）
    float slow = 0.0f;             // tick の度に中の敵の移動速度をこれだけ落とす（0〜1、15 段階に丸める。エリート・Boss は半分）
    float freeze = 0.0f;           // tick で当たった敵をこの秒数凍らせる（0〜3.75、0.25 秒刻みに丸める。エリート・Boss は半分）
    bool  cameraShake = false;     // 出た時にカメラを揺らす（爆発・光線）
    float heat = 0.0f;             // 草に火を付ける熱（0 = 付けない、1 = 爆発。GrassFireField が vfxFile のレシピ毎に表にして読む）
    float wet = 0.0f;              // 砂漠の砂を濡らす（0〜1。SandField が heat と一緒にレシピ毎の表にして読む）
    float push = 0.0f;             // tick で中の敵をプレイヤーから離れる方へ吹き飛ばす強さ（0〜1、15 段階。1 = 約 3.5m。エリート半分・ボス 0。
                                   // flags の光線チャンネルの 4 bit を使うので光線（Beam）とは併用不可）
    float pull = 0.0f;             // tick で中の敵を範囲の中心へ引き寄せる強さ（0〜1、15 段階。吹き飛ばしと同じ 4 bit を使うので push とは併用不可、
                                   // push が優先。エリート半分・ボス 0）
    float forward = 0.0f;          // プレイヤーの位置に出す時、一番近い敵の方へこれだけ（m）寄せる（突風の「前に吹く」感じ。標的が居なければ 0）
    float toxin = 0.0f;            // 1 tick の威力のうちこの割合（0〜1、15 段階）はすぐに与えず「毒素」として敵に溜め、1 秒かけて削る。
                                   // 毒素を持つ範囲は同じ敵に重ならない（一番強い 1 つだけ）
    bool  splashOnly = false;      // 最初の tick だけダメージ、残りの tick は減速などだけ（泥沼：落ちた時の飛沫）
    int   element = 0;             // ダメージの属性（Swarm::DamageElement。json "element"。ダメージの数字の色だけ）

    // ---- Beam のみ ----
    float length = 18.0f;          // 射程（m）。地形に当たればそこまで
    float chargeTime = 0.5f;       // 撃つ前の溜め（秒）。この間は判定が無く、VFX だけ出ている

    // ---- Roam のみ（竜巻）----
    float roamSpeed = 3.0f;        // 進む速さ m/s（プレイヤーに一番近い敵の方へ向きを回しながら）

    // ---- Blades のみ（回る剣）----
    int   bladeCount = 3;          // 同時に回る剣の数（等間隔）
    float bladeLength = 1.3f;      // 剣の長さ m（剣先 = radius、柄 = radius - bladeLength）
    float spinSpeed = 300.0f;      // 回る速さ（度/秒）
    std::string bladeModel;        // 剣のモデル（Assets/ からのパス。先端 +Y の FBX）

    // ---- Bats のみ（吸血コウモリ）----
    int   batCount = 4;            // 1 回に放つ数
    float batSpeed = 13.0f;        // 飛ぶ速さ m/s（戻りは WeaponSystem::BatLook::returnSpeedMul 倍）
    float batHeal = 0.15f;         // 噛んだ威力のこの割合を、戻った時にプレイヤーの HP へ

    // 見た目。Assets/Data/VFXData/ の json のファイル名（拡張子込み）。空 = 無し
    std::string vfxFile;
    // 光線型で、終点（標的）に CPU で再生する見た目（json "hitVfx"。空 = 無し。アークボルトの命中の火花）
    std::string hitVfxFile;
    // 出た時の音（Assets/Data/Audio/Sounds.json の cue の名前。空 = 鳴らさない）。
    // GPU で生まれた範囲は vfxFile のレシピ毎に数えて鳴らす（同じ vfxFile の範囲は同じ音になる）
    std::string sound;

    // ---- エディタの試射用 ----
    bool  previewAtTarget = true;      // true = 一番近い標的の足元 / false = 銃口（= プレイヤー）の位置
    float previewInterval = 1.5f;

    // 実際の tick 間隔（OneShot は 2 回目が来ない値）
    float EffectiveTickInterval() const { return (kind == Kind::OneShot || kind == Kind::Detonate) ? 1.0e9f : tickInterval; }
    bool  IsBeam() const { return kind == Kind::Beam; }
    bool  IsRoam() const { return kind == Kind::Roam; }
    bool  IsDetonate() const { return kind == Kind::Detonate; }
    bool  IsBlades() const { return kind == Kind::Blades; }
    bool  IsBats() const { return kind == Kind::Bats; }
    uint32_t Flags(bool atCaster) const;
    // 追加値（毒素の割合・飛沫・属性）。Area::extra / AreaDef::extra に入れる（Swarm::kAreaExtra*）
    uint32_t Extra() const;
    // 吹き飛ばし / 引き寄せの強さ 0..15（Area::pushQ / pullQ）
    uint32_t PushQ() const;
    uint32_t PullQ() const;

    // CPU から出す時の形。vfxType は 0（見た目は CPU が再生する）
    Swarm::Area MakeArea(const DirectX::SimpleMath::Vector3& center, bool atCaster) const;

    nlohmann::json ToJson() const;
    void FromJson(const nlohmann::json& j);
};

namespace AreaProfileDB
{
    inline constexpr const char* kDir = "Assets/Data/AreaData/";
    inline constexpr const char* kVfxDir = "Assets/Data/VFXData/";

    void LoadAll();

    int  Count();
    AreaProfile& At(int index);

    // 名前 → 番号。無ければ 0（無し）
    int  IndexOf(const std::string& name);

    int  Add(const AreaProfile& p);
    bool Save(int index);

    // GPU の雛形表。弾の命中で出す時に引かれる。
    // vfxFile が VFXDatabase に登録済みなら、その粒子が GPU 側で出る（未登録なら見た目無し）
    std::vector<Swarm::AreaDef> BuildDefs(const SwarmVFXTable& vfxTable);

    // vfxFile → VFXId。VFXDatabase に無ければ None
    VFXId FindVFXId(const std::string& vfxFile);
}
