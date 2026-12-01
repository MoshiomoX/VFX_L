# ============================================================
# PackSubmission.ps1
# 就職作品として渡すフォルダを作る（ゲーム本体 + ソース）。ビルドもゲームの起動もしない。
#   <Out>\Game   : Demo ビルドの exe・DLL・Shader\*.cso と、Assets の実体（x64\Demo\Assets はジャンクションなので元から写す）
#   <Out>\Project: slnx（VS 2026 で開く）・vcxproj・ソース・シェーダー・ThirdParty・ビルドに要る Tools と、Game と同じ Assets
# 入れない物：内部メモ（CLAUDE.md・docs など）、個人の設定 / 進行、試しの地図、ビルドの中間物、.git / .vs
#
# 使い方:
#   一覧だけ（既定。何も写さない）:
#     powershell -NoProfile -ExecutionPolicy Bypass -File Tools/PackSubmission.ps1
#   実際に写す:
#     powershell -NoProfile -ExecutionPolicy Bypass -File Tools/PackSubmission.ps1 -Copy
#   出力先を変える: -Out <フォルダ>（既に中身が有るフォルダには写さない）
# ============================================================
param(
    [string]$Out = "C:\VFX_Project\RunePack_Submission",
    [string]$Config = "Demo",
    [switch]$Copy
)
$ErrorActionPreference = "Stop"
$Root = Split-Path $PSScriptRoot -Parent          # リポジトリの根
$Proj = Join-Path $Root "VFX_L"                   # vcxproj の有るフォルダ
$Bin  = Join-Path $Root "x64\$Config"             # ビルドの出力
$ListFile = Join-Path $env:TEMP "RunePack_submission_list.txt"

function Rel([string]$base, [string]$full) { return $full.Substring($base.Length).TrimStart('\') }

# ------------------------------------------------------------
# ゲーム本体
# ------------------------------------------------------------
$game = New-Object System.Collections.Generic.List[object]   # @{ Src; Dst }
$exe = Join-Path $Bin "VFX_L.exe"
if (-not (Test-Path $exe)) { throw "$exe がありません。先に $Config|x64 をビルドしてください" }
$game.Add(@{ Src = $exe; Dst = "VFX_L.exe" })
Get-ChildItem $Bin -Filter *.dll -File | ForEach-Object { $game.Add(@{ Src = $_.FullName; Dst = $_.Name }) }
Get-ChildItem (Join-Path $Bin "Shader") -Recurse -File -Filter *.cso | ForEach-Object {
    $game.Add(@{ Src = $_.FullName; Dst = "Shader\" + (Rel (Join-Path $Bin "Shader") $_.FullName) })
}

# Assets：個人の設定・進行・音量、地図エディタの試しの地図は入れない（無ければ既定値で始まる）
$assetSkip = @(
    'Data\Settings.json',
    'Data\Progress.json',
    'Data\Audio\Settings.json'
)
$assets = Join-Path $Proj "Assets"
Get-ChildItem $assets -Recurse -File | ForEach-Object {
    $r = Rel $assets $_.FullName
    if ($assetSkip -contains $r) { return }
    if ($r -like 'Data\MapData\*.vmap') { return }
    if ($_.Name -in @('Thumbs.db', 'desktop.ini')) { return }
    $game.Add(@{ Src = $_.FullName; Dst = "Assets\" + $r })
}
$assetList = @($game | Where-Object { $_.Dst -like 'Assets\*' })

# ------------------------------------------------------------
# ソース
# ------------------------------------------------------------
$src = New-Object System.Collections.Generic.List[object]
foreach ($f in @('VFX_L.slnx','.editorconfig', 'Tools\HlslEncoding.targets', 'Tools\FixHlslEncoding.ps1')) {
    $p = Join-Path $Root $f
    if (-not (Test-Path $p)) { throw "$p がありません" }
    $src.Add(@{ Src = $p; Dst = $f })
}
$codeExt = @('.cpp', '.h', '.hpp', '.c', '.inl', '.hlsl', '.hlsli', '.fx', '.fxh')
$projFiles = @('VFX_L.vcxproj', 'VFX_L.vcxproj.filters', 'packages.config')
$skipDirs = @('x64', 'Assets', 'VFX_L', '.vs')   # VFX_L\VFX_L は中間物だけ
Get-ChildItem $Proj -Recurse -File | ForEach-Object {
    $r = Rel $Proj $_.FullName
    $top = $r.Split('\')[0]
    if ($r.Contains('\') -and $skipDirs -contains $top) { return }
    $keep = ($top -eq 'ThirdParty' -and $r.Contains('\')) -or      # 外部ライブラリはライセンスごと全部
            ($codeExt -contains $_.Extension.ToLower()) -or
            (-not $r.Contains('\') -and $projFiles -contains $_.Name)
    if ($keep) { $src.Add(@{ Src = $_.FullName; Dst = "VFX_L\" + $r }) }
}
# ソースからビルドしてそのまま動かせるよう、Assets もゲームと同じ物を入れる（ビルド後に x64\<構成>\Assets がここを指す）
foreach ($e in $assetList) { $src.Add(@{ Src = $e.Src; Dst = "VFX_L\" + $e.Dst }) }

# ------------------------------------------------------------
# 確認
# ------------------------------------------------------------
$warn = New-Object System.Collections.Generic.List[string]

# vcxproj に載っている物が全部入っているか（Assets の物はゲーム側に有ればよい）
$have = @{}
foreach ($e in $src) { $have[$e.Dst.ToLower()] = $true }
$xml = [xml](Get-Content (Join-Path $Proj "VFX_L.vcxproj") -Raw -Encoding UTF8)
$items = $xml.Project.ItemGroup | ForEach-Object { $_.ChildNodes } | Where-Object { $_.Include -and $_.LocalName -in @('ClCompile', 'ClInclude', 'FxCompile', 'None') }
foreach ($it in $items) {
    $inc = $it.Include
    if ($inc -like 'Assets\*') {
        if (-not (Test-Path (Join-Path $Proj $inc))) { $warn.Add("vcxproj の $inc が見つからない") }
        continue
    }
    if (-not $have.ContainsKey(("VFX_L\" + $inc).ToLower())) { $warn.Add("vcxproj の $inc がソースの一覧に無い") }
}

# Demo ビルドがソースより古くないか
$newest = $src | Where-Object { $_.Dst -like 'VFX_L\*' -and $_.Dst -notlike 'VFX_L\Assets\*' } | ForEach-Object { Get-Item $_.Src } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
$exeTime = (Get-Item $exe).LastWriteTime
if ($newest.LastWriteTime -gt $exeTime) {
    $warn.Add("$Config ビルド（$exeTime）が $($newest.Name)（$($newest.LastWriteTime)）より古い：ビルドし直してから写すこと")
}

# 一覧
function Size($list) { ($list | ForEach-Object { (Get-Item $_.Src).Length } | Measure-Object -Sum).Sum / 1MB }
$lines = @()
$lines += "# Game ($($game.Count) files)"
$lines += $game | ForEach-Object { "Game\" + $_.Dst }
$lines += "# Project ($($src.Count) files)"
$lines += $src | ForEach-Object { "Project\" + $_.Dst }
$lines | Set-Content $ListFile -Encoding UTF8

"Game   : {0,6} files  {1,8:N1} MB" -f $game.Count, (Size $game)
"Project: {0,6} files  {1,8:N1} MB" -f $src.Count, (Size $src)
"Game\Assets の内訳:"
$game | Where-Object { $_.Dst -like 'Assets\*' } | Group-Object { $_.Dst.Split('\')[1] } | ForEach-Object {
    "  {0,-12} {1,6} files  {2,8:N1} MB" -f $_.Name, $_.Count, (Size $_.Group)
}
"Project の内訳:"
$src | Group-Object { $p = $_.Dst.Split('\'); if ($p.Count -gt 2) { $p[1] } else { '(root)' } } | Sort-Object Name | ForEach-Object {
    "  {0,-12} {1,6} files  {2,8:N1} MB" -f $_.Name, $_.Count, (Size $_.Group)
}
"一覧: $ListFile"
if ($warn.Count) { "注意:"; $warn | ForEach-Object { "  - $_" } } else { "注意: なし" }

if (-not $Copy) { "（一覧だけ。写すときは -Copy）"; return }

# ------------------------------------------------------------
# 写す
# ------------------------------------------------------------
if ((Test-Path $Out) -and (Get-ChildItem $Out -Force | Select-Object -First 1)) {
    throw "$Out に既に物が有ります。空のフォルダか、無いフォルダを指定してください"
}
foreach ($pair in @(@{ Dir = 'Game'; List = $game }, @{ Dir = 'Project'; List = $src })) {
    foreach ($e in $pair.List) {
        $dst = Join-Path (Join-Path $Out $pair.Dir) $e.Dst
        New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath $e.Src -Destination $dst
    }
}
New-Item -ItemType Directory -Force (Join-Path $Out "Game\Assets\Data\MapData") | Out-Null
"写した: $Out"
