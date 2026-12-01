// ============================================================
// SwarmEnemyDrawCBs.h
// 雑魚の体を描く VS の定数（b4）。
// EnemyAnimCB = SwarmEnemyVS（生きている敵の部品アニメ）、CorpseCB = SwarmCorpseVS（砕け散り）。
// SwarmSystem が持ち、飾り（SwarmListLooks）も同じ定数を書き換えて描く。
// ============================================================
#pragma once
#include <SimpleMath.h>
#include <cstdint>

namespace Swarm
{
    // 部品アニメの表: [クリップ][フレーム][部品] の行列。行列は「焼いた姿勢の部品 → そのフレームの部品」の差分
    // （頂点は焼いた姿勢で入っているので、VS はこれを掛けるだけで動く）。
    // クリップ: 0 待機 / 1 歩き / 2 近接攻撃。どれを出すかは VS が敵の状態から決める
    struct EnemyAnimCB
    {
        uint32_t part = 0;           // 今描いている submesh（描画毎に書き換える）
        uint32_t partCount = 0;
        uint32_t enabled = 0;        // 0 = 表が無い → VS は従来の procedural な揺れ
        uint32_t mode = 0;           // 0 = 部品（part）と一緒に動く、1 = Boss の飾りで体の軸の周りを回る、2〜6 は BossDecoration を参照
        uint32_t clipStart[4] = {};  // 表の中の最初のフレーム番号
        uint32_t clipFrames[4] = {};
        float    clipLength[4] = {}; // 秒
        float    time = 0.0f;        // 待機に使う時計（秒）
        float    walkRate = 1.0f;    // 歩きの再生速度
        float    orbitSpeed = 0.0f;  // mode 1 の回る速さ rad/s
        float    hunch = 0.0f;       // 猫背（狼人）：0 以外なら hunchPivot.xyz（腰）を通る横軸の周りに部品ごと前へ倒す rad（歩くと更に深く）
        float    flap[4] = {};       // mode 2（ガーゴイルの翼）：付け根 xyz、w = +1 右 / -1 左
        float    hinge[4] = {};      // 第 2 関節（狼人の膝 / 骸の王の肘）：xyz、w = 曲げ rad（0 = 無し）
        float    hunchPivot[4] = {}; // 猫背の軸（狼人の腰）：xyz、w は未使用
    };
    static_assert(sizeof(EnemyAnimCB) == 128, "EnemyAnimCB layout mismatch");

    // SwarmCorpseVS の b4（砕け散り）
    struct CorpseCB
    {
        uint32_t part = 0, _pad0 = 0;
        float time = 0.0f, life = 0.9f;
        float gravity = 18.0f, fling = 3.5f, up = 4.5f, spin = 9.0f;
        float bounce = 0.35f, flash = 3.0f, flashTime = 0.08f, shrinkStart = 0.55f;
        DirectX::SimpleMath::Vector4 pivot[8] = {};
    };
    static_assert(sizeof(CorpseCB) == 176, "CorpseCB layout mismatch");
}
