// ============================================================
// StagingRing.h
// GPU の buffer を CPU へ待たずに読み戻す、staging 5 枚の輪転。
//
//   Copy   : GPU の buffer を次の 1 枚へ写す（GPU 内の操作なので CPU は待たない）。写す度に通し番号を付ける
//   TryRead: まだ読んでいない写しを新しい順に DO_NOT_WAIT で Map し、GPU が書き終えた一番新しい 1 枚を読む。
//            どれもまだなら即失敗で戻り、読み手は前回の値のまま
//
// CPU は GPU より最大 3 フレーム先へ進む（D3D11 の既定）。GPU が重くても 4 フレーム前の写しは書き終わっているので、
// 5 枚あれば読めないまま止まり続けることはない。
// ブロッキングの Map（D3D11_MAP_READ だけ）は使わない。GPU の完了を待つのでパイプラインが切れる。
// stale = KillAll の前に写した 1 枚の印（MarkStale）。stale の写しは飛ばさず、それより新しい写しより先に読ませる
// （読み手が「消す前の出来事」として捨てる位置を進められるように）。
// ============================================================
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>

class StagingRing
{
public:
    static constexpr int kCount = 5;

    // bytes の staging を作る。通し番号・stale の印と書き込み位置も戻す
    bool Create(ID3D11Device* device, UINT bytes)
    {
        D3D11_BUFFER_DESC sd = {};
        sd.ByteWidth = bytes;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        for (int i = 0; i < kCount; ++i)
        {
            if (FAILED(device->CreateBuffer(&sd, nullptr, &m_Staging[i]))) return false;
            m_Serial[i] = 0;
            m_Stale[i] = false;
        }
        m_Write = 0;
        m_Copies = 0;
        m_LastRead = 0;
        m_MissRun = 0;
        return true;
    }

    void Release()
    {
        for (auto& s : m_Staging) s.Reset();
    }

    // src を次の 1 枚へ写す（待たない）。写した 1 枚は stale でなくなる
    void Copy(ID3D11DeviceContext* ctx, ID3D11Resource* src)
    {
        if (!src || !m_Staging[m_Write]) return;
        ctx->CopyResource(m_Staging[m_Write].Get(), src);
        m_Serial[m_Write] = ++m_Copies;
        m_Stale[m_Write] = false;
        m_Write = (m_Write + 1) % kCount;
    }

    // まだ読んでいない写しのうち、書き終えた一番新しい 1 枚を待たずに読む。読めたら read(const void* data, bool stale) を
    // 呼んで true。それより古い未読の写しは読まずに捨てる（同じ写しを 2 回読むことはない）
    template <class F>
    bool TryRead(ID3D11DeviceContext* ctx, F&& read)
    {
        // 未読の写し（新しい順）。stale の写しがあれば、stale の物だけ（それより新しい物を先に読ませない）
        int unread[kCount];
        int n = 0;
        bool anyStale = false;
        for (int k = 1; k <= kCount; ++k)
        {
            const int i = (m_Write - k + kCount) % kCount;
            if (m_Serial[i] <= m_LastRead || !m_Staging[i]) break;
            unread[n++] = i;
            anyStale = anyStale || m_Stale[i];
        }
        for (int j = 0; j < n; ++j)
        {
            const int i = unread[j];
            if (anyStale && !m_Stale[i]) continue;
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            const HRESULT hr = ctx->Map(m_Staging[i].Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
            if (FAILED(hr) || hr == DXGI_ERROR_WAS_STILL_DRAWING) continue;   // まだ。古い方を試す
            read(static_cast<const void*>(mapped.pData), m_Stale[i]);
            ctx->Unmap(m_Staging[i].Get(), 0);
            m_Stale[i] = false;
            m_LastRead = m_Serial[i];
            m_MissRun = 0;
            return true;
        }
        ++m_MissRun;
        return false;
    }

    // まだ読んでいない写しを全部 stale にする（KillAll の前の出来事を捨てる用）
    void MarkStale()
    {
        for (int i = 0; i < kCount; ++i) m_Stale[i] = (m_Serial[i] > m_LastRead);
    }

    uint32_t Copies() const { return m_Copies; }          // これまでに写した数（= 一番新しい写しの通し番号）
    uint32_t LastReadSerial() const { return m_LastRead; } // 最後に読めた写しの通し番号（0 = まだ無い）
    uint32_t MissRun() const { return m_MissRun; }         // 続けて新しい写しが読めなかった TryRead の回数

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Staging[kCount];
    uint32_t m_Serial[kCount] = {};   // その 1 枚の写しの通し番号（0 = まだ写していない）
    bool m_Stale[kCount] = {};        // KillAll の前の写しか
    int  m_Write = 0;                 // 次に写す 1 枚
    uint32_t m_Copies = 0;
    uint32_t m_LastRead = 0;
    uint32_t m_MissRun = 0;
};
