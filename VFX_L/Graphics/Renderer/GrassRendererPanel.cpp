// ============================================================
// GrassRendererPanel.cpp
// GrassRenderer の ImGui パネルと、自動テスト用の踏み跡の読み戻し
// ============================================================
#include "Graphics/Renderer/GrassRenderer.h"
#include "imgui.h"

#include <DirectXPackedVector.h>

using DirectX::SimpleMath::Vector2;

// TEMP-TEST: 踏み跡の読み戻し（自動テスト envfx）
bool GrassRenderer::DebugTrampleStats(const Vector2& centerXZ, float radius, float minStrength, int& count, float& maxStrength)
{
    count = 0;
    maxStrength = 0.0f;
    if (!m_Context || !m_Device || !m_TrampleTex[m_TrampleCur]) return false;
    if (!m_TrampleStaging)
    {
        D3D11_TEXTURE2D_DESC td = {};
        m_TrampleTex[0]->GetDesc(&td);
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(m_Device->CreateTexture2D(&td, nullptr, &m_TrampleStaging))) return false;
    }
    m_Context->CopyResource(m_TrampleStaging.Get(), m_TrampleTex[m_TrampleCur].Get());
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(m_Context->Map(m_TrampleStaging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
    const float texel = m_MapSize.x / (float)kTrampleSize;
    const int cx = (int)((centerXZ.x - m_MapOrigin.x) / texel), cy = (int)((centerXZ.y - m_MapOrigin.y) / texel);
    const int r = (int)std::ceil(radius / texel);
    for (int y = (std::max)(cy - r, 0); y <= (std::min)(cy + r, kTrampleSize - 1); ++y)
    {
        const auto* row = reinterpret_cast<const DirectX::PackedVector::HALF*>(
            static_cast<const uint8_t*>(mapped.pData) + (size_t)y * mapped.RowPitch);
        for (int x = (std::max)(cx - r, 0); x <= (std::min)(cx + r, kTrampleSize - 1); ++x)
        {
            const float wx = m_MapOrigin.x + ((float)x + 0.5f) * texel, wz = m_MapOrigin.y + ((float)y + 0.5f) * texel;
            if ((wx - centerXZ.x) * (wx - centerXZ.x) + (wz - centerXZ.y) * (wz - centerXZ.y) > radius * radius) continue;
            const float vx = DirectX::PackedVector::XMConvertHalfToFloat(row[x * 2]);
            const float vy = DirectX::PackedVector::XMConvertHalfToFloat(row[x * 2 + 1]);
            const float s = std::sqrt(vx * vx + vy * vy);
            if (s >= minStrength) ++count;
            maxStrength = (std::max)(maxStrength, s);
        }
    }
    m_Context->Unmap(m_TrampleStaging.Get(), 0);
    return true;
}

void GrassRenderer::DrawImGui()
{
    if (!ImGui::CollapsingHeader("草")) return;

    auto& s = m_Settings;
    ImGui::Checkbox("有効##grass", &s.enabled);
    ImGui::SameLine();
    ImGui::Text("草の本数 %u / %u", m_LastCount, kMaxBlades);
    ImGui::DragFloat("間隔", &s.spacing, 0.005f, 0.05f, 1.0f, "%.3f m");
    ImGui::DragFloat("最大距離##grass", &s.maxDistance, 0.5f, 5.0f, 150.0f, "%.0f m");
    ImGui::DragFloat("最大密度を保つ距離", &s.fullDensityDistance, 0.5f, 0.0f, 150.0f, "%.0f m");
    ImGui::SliderFloat("遠くの密度", &s.farDensity, 0.0f, 1.0f);
    ImGui::DragFloatRange2("高さ##grass", &s.heightMin, &s.heightMax, 0.005f, 0.02f, 2.0f, "%.2f m");
    ImGui::DragFloatRange2("幅##grass", &s.widthMin, &s.widthMax, 0.001f, 0.005f, 0.3f, "%.3f m");
    ImGui::SliderFloat("反り", &s.curlMax, 0.0f, 0.9f);
    ImGui::DragFloat("最大傾斜##grass", &s.maxSlope, 0.02f, 0.1f, 5.0f);
    ImGui::ColorEdit3("根元の色", &s.rootColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::ColorEdit3("先端の色", &s.tipColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SeparatorText("風");
    ImGui::SliderFloat("風の強さ x1 での曲がり", &s.windStrength, 0.0f, 1.0f);
    ImGui::TextDisabled("向き / 速さ / 波: 天気パネル (全体の風)、現在の強さ x%.2f", m_Wind.strength);
    ImGui::SeparatorText("炎 (GrassFireField)");
    ImGui::SliderFloat("焼けた後の縮み", &s.fireShrink, 0.0f, 0.95f);
    ImGui::DragFloat("残り火の光", &s.fireGlow, 0.05f, 0.0f, 10.0f);
    ImGui::SeparatorText("踏み跡");
    ImGui::DragFloat("半径##trample", &s.trampleRadius, 0.01f, 0.0f, 3.0f, "%.2f m");
    ImGui::DragFloat("スライディング時の半径", &s.trampleSlideRadius, 0.01f, 0.0f, 3.0f, "%.2f m");
    ImGui::DragFloat("起き上がる時間", &s.trampleRecover, 0.05f, 0.05f, 20.0f, "%.2f s");
    ImGui::SliderFloat("曲がり##trample", &s.trampleBend, 0.0f, 1.0f);
    ImGui::SeparatorText("敵の群れによる踏み跡");
    ImGui::DragFloat("爆発の半径倍率", &s.blastTrample, 0.02f, 0.0f, 3.0f);
    ImGui::DragFloat("ビームの帯の半径倍率", &s.beamTrample, 0.05f, 0.0f, 5.0f);
    ImGui::SliderFloat("敵の足元の強さ", &s.enemyTrample, 0.0f, 1.0f);
    ImGui::DragFloat("敵の足元の半径", &s.enemyRadius, 0.01f, 0.05f, 1.5f, "%.2f m");
    ImGui::TextDisabled("範囲攻撃 %s  敵 %s", m_AreaSRV ? "オン" : "オフ", m_EnemySRV ? "オン" : "オフ");
    // ---- 細部 ----
    ImGui::SeparatorText("突風の波 + つや (裏返った草)");
    ImGui::DragFloat("波 2 の角度", &s.wave2Angle, 1.0f, -180.0f, 180.0f, "%.0f deg");
    ImGui::DragFloat("波 2 のスケール倍率", &s.wave2ScaleMul, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat("波 2 の速度倍率", &s.wave2SpeedMul, 0.05f, 0.0f, 10.0f);
    ImGui::SliderFloat("波 2 の重み", &s.wave2Weight, 0.0f, 1.0f);
    ImGui::ColorEdit3("つやの色", &s.sheenColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat("つやの量", &s.sheenAmount, 0.0f, 1.5f);
    ImGui::DragFloat("風のプレビュー倍率 (TEMP)", &s.debugWindMul, 0.05f, 0.0f, 8.0f);
    ImGui::SeparatorText("風源 (竜巻 / 渦 / 突風)");
    ImGui::DragFloat("倒れる風速", &s.vortexLaySpeed, 0.1f, 0.1f, 30.0f, "%.1f m/s");
    ImGui::DragFloat("巻き上がる上昇気流", &s.vortexLiftSpeed, 0.1f, 0.1f, 20.0f, "%.1f m/s");
    ImGui::SliderFloat("はためき", &s.vortexFlutter, 0.0f, 0.8f);
    ImGui::SliderFloat("巻き上がりのねじれ", &s.vortexTwist, 0.0f, 4.0f, "%.2f rad");
    ImGui::SliderFloat("通り跡の強さ", &s.trailStrength, 0.0f, 1.0f);
    ImGui::DragFloat("通り跡が最大になる風速", &s.trailSpeed, 0.1f, 0.1f, 30.0f, "%.1f m/s");
    ImGui::TextDisabled("風源 %s (通り跡は踏み跡と同じく「起き上がる時間」で戻る)", m_WindSourceSRV ? "オン" : "オフ");
    ImGui::SeparatorText("草の形");
    ImGui::SliderFloat("草自体のねじれ", &s.twistMax, 0.0f, 2.0f, "%.2f rad");
    ImGui::SliderFloat("枯れた草が混ざる割合", &s.dryShare, 0.0f, 0.5f);
    ImGui::ColorEdit3("枯れ草の色", &s.dryColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}
