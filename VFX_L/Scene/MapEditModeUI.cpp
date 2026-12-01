// ============================================================
// MapEditModeUI.cpp
// 戦闘の地図の編集：ImGui の窓（地図の読み書き・機能付きの置き物・選んだ物の中身）
// ============================================================
#include "Scene/MapEditMode.h"
#include "Camera/FlyCamera.h"
#include "Core/Application.h"
#include "Graphics/Model/Model.h"
#include "imgui.h"

using namespace DirectX::SimpleMath;

namespace
{
    const char* KindName(uint16_t kind)
    {
        static const char* kNames[] = { "床", "外壁", "山頂の坂", "洞窟の坂", "洞窟の天井", "高台", "台地",
            "裾", "木", "岩", "茂み", "縁の岩", "遺跡の壁", "松明", "天井の岩", "配置物 (エディタ)", "丘",
            "段々台地" };   // MapData::Kind と同じ順
        return kind < std::size(kNames) ? kNames[kind] : "?";
    }
}

void MapEditMode::DrawWindow(FlyCamera& camera)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();   // 別窓が有効なので、位置は本体の窓からの相対で決める
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - 370.0f, vp->Pos.y + 40.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360.0f, 640.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("戦闘マップエディタ###Battle Map Editor");

    // ---- 地図 ----
    ImGui::SeparatorText("マップ (Assets/Data/MapData/<名前>.vmap)");
    ImGui::InputText("名前", m_NameBuf, sizeof(m_NameBuf));
    ImGui::BeginDisabled(!m_Loaded);
    if (ImGui::Button("保存 (Ctrl+S)")) Save();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("読み込み")) Load(m_NameBuf);
    ImGui::SameLine();
    if (ImGui::Button("一覧を更新")) m_Files = MapData::List();
    if (m_Files.empty() && !m_Loaded) m_Files = MapData::List();
    if (!m_Files.empty() && ImGui::BeginListBox("##maps", ImVec2(-FLT_MIN, 4.0f * ImGui::GetTextLineHeightWithSpacing())))
    {
        for (const auto& f : m_Files)
            if (ImGui::Selectable(f.c_str(), f == m_NameBuf))
                strcpy_s(m_NameBuf, f.c_str());
        ImGui::EndListBox();
    }

    ImGui::SeparatorText("シードから新しいマップを作る");
    ImGui::InputInt("シード", &m_GenSeed);
    const char* biomes[] = { "草原 (ステージ 1)", "砂漠 (ステージ 2)", "遺跡 (ステージ 3)" };
    ImGui::Combo("バイオーム", &m_GenBiome, biomes, 3);
    if (ImGui::Button("生成"))
        Generate((uint32_t)(std::max)(m_GenSeed, 0), m_GenBiome);
    ImGui::SetItemTooltip("このシードで戦闘が作るのと同じ地形を生成する。それを編集して保存する");

    if (!m_Status.empty()) ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), "%s", m_Status.c_str());
    if (!m_Loaded)
    {
        ImGui::TextWrapped("保存したマップを読み込むか、シードから生成して始める。");
        ImGui::End();
        return;
    }

    ImGui::Text("%s%s   シード %u   置物 %zu 個", m_NameBuf, m_Dirty ? " *" : "", m_Map.seed, m_Map.props.size());
    if (ImGui::Button("保存して遊ぶ (F1 の戦闘)") && Save())
    {
        // 次に始まる戦闘シーンがこの地図を読む（戦闘の Terrain パネルの Regenerate で外れる）
        MapData::PlayOverride() = m_NameBuf;
        Application::Get().GetGame().GetSceneManager().RequestChangeScene(SceneType::COLLISION_TEST);
    }

    ImGui::Checkbox("動かした時に地面に沿わせる", &m_GroundFollow);
    ImGui::Checkbox("衝突 (緑) / 塞いだマス (赤) を表示", &m_ShowCollision);

    // ---- 機能付きの置き物 ----
    ImGui::SeparatorText("プレハブ (そのまま戦闘で機能する)");
    int crates = 0, gates = 0;
    for (const auto& p : m_Map.placements) (p.type == MapData::kPlaceBossGate ? gates : crates)++;
    ImGui::Text("報酬箱: %d   ボスの門: %d", crates, gates);
    if (ImGui::Button("報酬箱を追加"))
        m_Sel = { SelType::Placement, 0, AddPlacement(MapData::kPlaceCrate, ScreenCenterGround(camera)) };
    ImGui::SameLine();
    if (ImGui::Button(gates ? "ボスの門をここへ移動" : "ボスの門を追加"))
        m_Sel = { SelType::Placement, 0, AddPlacement(MapData::kPlaceBossGate, ScreenCenterGround(camera)) };
    ImGui::TextDisabled("画面中央の地面に置かれる。");
    if (crates == 0) ImGui::TextDisabled("箱がない -> 戦闘でシードに従って箱が置かれる。");
    if (gates == 0) ImGui::TextDisabled("門がない -> 戦闘でシードに従って門が置かれる。");

    // ---- 手で置く見えない体積（衝突の箱 / 雑魚の通行を塞ぐ区域）----
    ImGui::SeparatorText("見えない体積 (衝突 / 通行止めの区域)");
    ImGui::Text("体積: %zu", m_Map.volumes.size());
    ImGui::SameLine();
    ImGui::Checkbox("表示##Show", &m_ShowVolumes);
    auto addVolume = [&](bool solid, bool blockMobs)
        {
            const Vector3 half(2.0f, 1.5f, 2.0f);
            Vector3 c = ScreenCenterGround(camera);
            c.y += half.y - 0.3f;   // 底を少し地面に埋める
            m_ShowVolumes = true;
            m_Sel = { SelType::Group, MapEdit::AddVolume(m_Map, c, half, solid, blockMobs), -1 };
            m_Dirty = true;
        };
    if (ImGui::Button("衝突の箱を追加")) addVolume(true, true);
    ImGui::SetItemTooltip("見えない壁: プレイヤーを止め、雑魚も通さない");
    ImGui::SameLine();
    if (ImGui::Button("雑魚の通行止めを追加")) addVolume(false, true);
    ImGui::SetItemTooltip("プレイヤーは通り抜けられる。雑魚はこのマスに入れない");

    // ---- 地形の部品（台地・高台・坂。4 歩目）----
    ImGui::SeparatorText("地形の部品 (台地 / 高台 / 坂)");
    if (!MapTerrainEdit::HasParts(m_Map))
        ImGui::TextDisabled("このマップは地形の部品ができる前に保存された: 編集するにはもう一度生成する。");
    else
    {
        ImGui::Text("部品: 箱 %zu 個, 坂 %zu 本", m_Map.blockParts.size(), m_Map.rampParts.size());
        if (ImGui::Button("台地を追加")) AddPart(camera, false);
        ImGui::SetItemTooltip("6 x 6 マス、高さ 3 m、坂 1 本。台地をクリックすると選択");
        ImGui::SameLine();
        if (ImGui::Button("高台を追加")) AddPart(camera, true);
        ImGui::SetItemTooltip("8 x 8 マス、高さ 6 m、幅いっぱいの草の坂 1 本 (スライディング用)");
    }

    DrawToolsUI(camera);   // 区域の筆・山頂 / 洞窟の坂・起伏の筆（MapEditModeTools.cpp）

    DrawInspector(camera);

    ImGui::SeparatorText("キー操作");
    ImGui::TextDisabled("左クリック 選択 / 配置   ギズモ 移動   R / Shift+R 回転");
    ImGui::TextDisabled("Del 削除   Ctrl+D 複製   F 注視   X 選択解除");
    ImGui::End();
}

// 選んだ物の中身
void MapEditMode::DrawInspector(FlyCamera& camera)
{
    ImGui::SeparatorText("選択中");
    Vector3 pos;
    if (!SelectionPos(pos))
    {
        m_Sel = {};
        ImGui::TextDisabled("(なし) - 木、岩、箱などをクリック");
        return;
    }

    const int volume = (m_Sel.type == SelType::Group) ? MapEdit::FindVolume(m_Map, m_Sel.group) : -1;
    if (m_Sel.type == SelType::Group && MapTerrainEdit::FindHill(m_Map, m_Sel.group) >= 0)
        DrawHillInspector();   // 丘の部品（MapEditModeTools.cpp）
    else if (m_Sel.type == SelType::Group && IsPartGroup(m_Sel.group))
        DrawPartInspector();   // 地形の部品（MapEditModeTerrainUI.cpp）
    else if (volume >= 0)
    {
        // 手で置いた見えない体積
        MapData::Volume& v = m_Map.volumes[(size_t)volume];
        ImGui::Text("見えない体積");
        bool changed = false;
        changed |= ImGui::DragFloat3("中心", &v.center.x, 0.05f);
        Vector3 size = v.half * 2.0f;
        if (ImGui::DragFloat3("サイズ (m)", &size.x, 0.05f, 0.2f, 200.0f))
        {
            const float bottom = v.center.y - v.half.y;   // 底の高さを保ったまま高さを変える
            v.half = Vector3((std::max)(size.x, 0.2f), (std::max)(size.y, 0.2f), (std::max)(size.z, 0.2f)) * 0.5f;
            v.center.y = bottom + v.half.y;
            changed = true;
        }
        changed |= ImGui::Checkbox("プレイヤーを止める (衝突)", &v.solid);
        changed |= ImGui::Checkbox("雑魚を通さない (グリッドのマス)", &v.blockMobs);
        ImGui::SetItemTooltip("雑魚は塞いだ 2 m のマスを迂回する。GPU の弾もそこで止まる");
        if (ImGui::Button("地面に置く"))
        {
            v.center.y = m_Grid.SampleHeight(v.center.x, v.center.z) + v.half.y - 0.3f;   // 少し埋める
            changed = true;
        }
        if (changed)
        {
            MapEdit::ApplyVolume(m_Map, m_Sel.group);
            m_Dirty = true;
        }
        int blocked = 0;
        for (const auto& b : m_Map.blocks) if (b.tag.group == m_Sel.group) blocked += b.w * b.d;
        ImGui::Text("雑魚の通行止め: %d マス", blocked);
    }
    else if (m_Sel.type == SelType::Placement)
    {
        auto& p = m_Map.placements[(size_t)m_Sel.placement];
        ImGui::Text("%s", p.type == MapData::kPlaceBossGate ? "ボスの門 (F でボスを呼ぶ)" : "報酬箱 (ゴールドを払って 4 つから 1 つ選ぶ)");
        Vector3 np = p.pos;
        if (ImGui::DragFloat3("位置", &np.x, 0.05f)) { p.pos = np; m_Dirty = true; }
        if (ImGui::DragFloat("ヨー", &p.yawDeg, 1.0f, 0.0f, 360.0f, "%.0f deg")) m_Dirty = true;
        if (ImGui::Button("地面に合わせる")) { p.pos.y = m_Grid.SampleHeight(p.pos.x, p.pos.z); m_Dirty = true; }
    }
    else
    {
        const int pi = MapEdit::FindProp(m_Map, m_Sel.group);
        const MapData::Prop cur = m_Map.props[(size_t)pi];
        const std::string& path = m_Map.models[(size_t)cur.model];
        const size_t slash = path.find_last_of('/');
        ImGui::Text("%s  (%s)", KindName(cur.tag.kind), path.substr(slash == std::string::npos ? 0 : slash + 1).c_str());

        Vector3 np = cur.pos;
        if (ImGui::DragFloat3("位置", &np.x, 0.05f))
        {
            // 数字で動かす時は地面に付けない（高さも直接決められるように）
            const bool follow = m_GroundFollow;
            m_GroundFollow = false;
            ApplyMove(np - cur.pos);
            m_GroundFollow = follow;
        }

        if (MapEdit::IsSimpleProp(m_Map, m_Sel.group))
        {
            MapEdit::Collision mode = MapEdit::CollisionOf(m_Map, m_Sel.group);
            auto& p = m_Map.props[(size_t)pi];
            bool changed = false;
            changed |= ImGui::DragFloat("ヨー", &p.yawDeg, 1.0f, 0.0f, 360.0f, "%.0f deg");
            float size = p.scale;
            if (ImGui::DragFloat("スケール", &size, 0.002f, 0.001f, 100.0f, "%.4f"))
            {
                // 底の高さを保ったまま拡縮する
                if (auto model = GetModel(path))
                    p.pos.y += model->GetBoundsMin().y * p.stretch.y * (p.scale - size);
                p.scale = size;
                changed = true;
            }
            Vector3 st = p.stretch;
            if (ImGui::DragFloat3("伸縮 (x, y, z)", &st.x, 0.01f, 0.05f, 200.0f, "%.2f"))
            {
                // 軸ごとの倍率（モデルのローカル軸）。底の高さは保つ
                st = Vector3((std::max)(st.x, 0.05f), (std::max)(st.y, 0.05f), (std::max)(st.z, 0.05f));
                if (auto model = GetModel(path))
                    p.pos.y += model->GetBoundsMin().y * p.scale * (p.stretch.y - st.y);
                p.stretch = st;
                changed = true;
            }
            ImGui::SetItemTooltip("スケールに掛ける軸ごとの倍率 (大岩はこれで山のように見せる)");
            int m = (int)mode;
            const char* modes[] = { "なし (飾りだけ)", "幹 (木: 0.6 m の柱)", "接地面 (岩: 底面全体)", "メッシュ (大岩: モデルの形)" };
            if (ImGui::Combo("衝突", &m, modes, 4)) { mode = (MapEdit::Collision)m; changed = true; }
            if (changed)
            {
                RefreshCollision(m_Sel.group, mode);
                m_Dirty = true;
            }
        }
        else
        {
            ImGui::TextDisabled("生成された外周の一部: 移動 / 削除のみ。");
        }

        int blocked = 0;
        for (const auto& b : m_Map.blocks) if (b.tag.group == m_Sel.group) blocked += b.w * b.d;
        ImGui::Text("雑魚の通行止め: %d マス", blocked);
    }

    if (ImGui::Button("注視 (F)")) FocusSelection(camera);
    ImGui::SameLine();
    if (ImGui::Button("複製 (Ctrl+D)")) DuplicateSelection();
    ImGui::SameLine();
    if (ImGui::Button("削除 (Del)")) DeleteSelection();
}
