// ============================================================
// SwarmDecoration.h
// 描画リストに付ける飾り（Boss・遺跡の敵・エリートの兜・翼・尾など）の 1 つ分。
// 飾りは焼いた雑魚の網と同じ空間（足元 = カプセルの下、+Z が正面）で作ったモデル（頂点色で塗る）。
// part の部品と一緒に動く（VS は同じ SwarmEnemyVS で g_AnimPart = part）。part = kDecoOrbit なら部品に付けず、
// 体の軸の周りを orbitSpeed で回る。体格・潜砂・点滅・凍った色は体と同じに掛かる。
// 作る側は Enemy/Boss/BossLooks*.cpp・Enemy/EnemyLooks*.cpp・Enemy/Elite/EliteLooks*.cpp、描くのは SwarmListLooks
// ============================================================
#pragma once
#include <SimpleMath.h>
#include <cstdint>
#include <memory>

class Model;

namespace Swarm
{
    constexpr uint32_t kDecoOrbit = 0xFFFFu;

    struct BossDecoration
    {
        std::shared_ptr<Model> model;
        uint32_t part = 0;
        float orbitSpeed = 0.0f;   // rad/s（kDecoOrbit の時）
        // ガーゴイルの翼：w != 0 なら part の動きの前に、xyz（焼いた網の空間の付け根）を通る前向きの軸の周りに
        // 回す（VS の g_AnimMode 2。眠り / 着地では垂れ、飛ぶ間は羽ばたき、急降下で上へ畳む）。w = +1 右の翼 / -1 左の翼
        DirectX::SimpleMath::Vector4 flap = { 0.0f, 0.0f, 0.0f, 0.0f };
        // サソリの尾：true なら VS の g_AnimMode 3 = flap.xyz（付け根）を通る横軸の周りに縦に揺れ、
        // 殴りの動作の間は flap.w（rad）だけ前へ振り下ろす（毒針で刺す）。part の動きはその後に掛かる
        bool tail = false;
        // 四足の脚（雄鹿）：true なら VS の g_AnimMode 4 = flap.xyz（脚の付け根）を通る横軸の周りに、歩きの時計で
        // 前後に振る（振幅 0.5 rad、位相 flap.w：左前 + 右後 0、右前 + 左後 π = 斜対歩）。止まっている時は真っ直ぐ。
        // 部品には付けない（torso に付けて体の上下だけ貰う。腕 / 脚の部品に付けると、軸から離れた脚が振り子のように暴れる）
        bool leg = false;
        // 虫の脚（大サソリ）：true なら VS の g_AnimMode 5 = flap.xyz（脚の付け根）を通る縦軸の周りに、歩きの時計で
        // 前後に掻く（振幅 0.38 rad、位相 flap.w。前へ戻す間は先ほど持ち上がる）。torso に付ける。
        bool insectLeg = false;
        // 猫背（月下の狼人）：0 以外なら hunchPivot.xyz（腰）を通る横軸の周りに hunch rad 前へ倒してから部品の動きを掛ける
        // （胴・頭・腕。歩く間は VS が 1.45 倍まで深くする）。leg と一緒なら hinge = 膝（xyz）+ 曲げ（w）= 脚を上げる間に膝が折れる、
        // 腕（leg + hunch）は殴りの動作で前へ振る
        float hunch = 0.0f;
        DirectX::SimpleMath::Vector4 hinge = { 0.0f, 0.0f, 0.0f, 0.0f };
        DirectX::SimpleMath::Vector3 hunchPivot = { 0.0f, 0.0f, 0.0f };
        // 浮く魔神（砂嵐の魔神）：true なら VS の g_AnimMode 6 = 部品の動き（歩き・殴りのクリップ）を掛けず、ゆっくり息をする。
        // flap.w != 0 なら腕：flap.xyz（肩）を通る横軸の周りに、詠唱（bossChargePose 0→1）で flap.w rad 振り上げ、
        // 叩き付け（1→1.3）で前下へ振り下ろす。hinge.w != 0 = 肘の有る腕（骸の王）：hinge.xyz = 肘、腕を上げると前腕が
        // 肘で hinge.w rad 折れる。待機の揺れも無し（手は地面に突いたまま）。torso に付ける
        bool floating = false;
    };
}
