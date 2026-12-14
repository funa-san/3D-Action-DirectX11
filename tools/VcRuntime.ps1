# Visual C++ のランタイム（msvcp140.dll など）を、exe の隣に置くための関数
#
# Release の exe は MSVCP140.dll・VCRUNTIME140.dll・VCRUNTIME140_1.dll を使う。
# これは Windows に最初から入っているものではなく、「Visual C++ 再頒布可能パッケージ」を入れた PC にしか無い。
# exe と同じフォルダーに置けば、パッケージが無い PC でも起動する（Microsoft が認めているアプリローカル配置）。
# Debug 用のランタイム（〜D.dll）は配れないので、ここでは扱わない。
#
# 使い方: . (Join-Path $PSScriptRoot "VcRuntime.ps1") のあとで Copy-VcRuntime $出力先

function Find-VcRuntimeDir {
    # インストールされている Visual Studio の場所は vswhere に聞く（版や Community/Professional の違いに左右されない）
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "vswhere.exe がありません。Visual Studio が入っている PC で実行してください" }

    $vsPath = & $vswhere -latest -products * -property installationPath
    if (-not $vsPath) { throw "Visual Studio が見つかりません" }

    # Redist\MSVC\<版>\x64\Microsoft.VC<番号>.CRT のうち、一番新しい版を使う（ビルドに使ったツールと同じか新しいものなら動く）
    $redist = Join-Path $vsPath "VC\Redist\MSVC"
    $crt = Get-ChildItem $redist -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Get-ChildItem (Join-Path $_.FullName "x64") -Directory -Filter "Microsoft.VC*.CRT" -ErrorAction SilentlyContinue } |
        Select-Object -First 1
    if (-not $crt) { throw "$redist の下に x64 の CRT フォルダーがありません（Visual Studio の C++ の機能を入れてください）" }
    return $crt.FullName
}

function Copy-VcRuntime([string]$Destination) {
    $crt = Find-VcRuntimeDir
    foreach ($name in @("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll")) {
        Copy-Item (Join-Path $crt $name) $Destination
    }
}
