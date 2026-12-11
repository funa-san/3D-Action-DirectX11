# この PC で遊ぶ・確かめるための実行環境を、デスクトップに Debug 版と Release 版の2つ作る
#
# 先に Visual Studio で DirectX113D と DriftGameServer を「Debug | x64」と「Release | x64」の両方でビルドしておく。
#
#   powershell -ExecutionPolicy Bypass -File tools\make_local_env.ps1
#
# できるもの（デスクトップの下）
#   DriftRacing-Debug\    開発ビルド。開発用の画面が出る。サーバーは最小化したコンソールで一緒に起動する（ログを見られる）
#   DriftRacing-Release\  配る形と同じビルド。開発用の画面は出ない。サーバーは画面を出さずに一緒に起動する
#
# どちらも DirectX113D.exe をダブルクリックするだけで、同じフォルダーの DriftGameServer.exe が一緒に起動し、
# ゲームを閉じるとサーバーも終わる（App/LocalServerLauncher）。
# 作り直すとフォルダーの中身は入れ替わる（中で変えた設定ファイルも元に戻る）
param(
    [string]$OutRoot = [Environment]::GetFolderPath("Desktop")
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$asset = Join-Path $root "DirectX113D\Asset"

function New-RunEnvironment([string]$Configuration, [bool]$WithSymbols) {
    $bin = Join-Path $root "x64\$Configuration"
    $clientExe = Join-Path $bin "DirectX113D.exe"
    $serverExe = Join-Path $bin "DriftGameServer.exe"
    foreach ($exe in @($clientExe, $serverExe)) {
        if (-not (Test-Path $exe)) { throw "$exe がありません。Visual Studio で $Configuration | x64 をビルドしてください" }
    }

    $out = Join-Path $OutRoot "DriftRacing-$Configuration"

    # 動いている間は exe を上書きできないので、先に知らせる
    $running = Get-Process -Name "DirectX113D", "DriftGameServer" -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($out, [StringComparison]::OrdinalIgnoreCase) }
    if ($running) { throw "$out のゲームかサーバーが動いています。閉じてからもう一度実行してください" }

    if (Test-Path $out) { Remove-Item $out -Recurse -Force }
    New-Item -ItemType Directory -Force $out | Out-Null

    # 画像・音・シェーダー・設定は、起動した場所（ダブルクリックなら exe のフォルダー）からの相対パス Asset\ で読む
    Copy-Item $clientExe $out
    Copy-Item $serverExe $out
    Copy-Item $asset (Join-Path $out "Asset") -Recurse

    # Debug 版は、落ちた時やデバッガーをつないだ時に、関数名と行が分かるようにシンボルも置く
    if ($WithSymbols) {
        foreach ($name in @("DirectX113D.pdb", "DriftGameServer.pdb")) {
            $pdb = Join-Path $bin $name
            if (Test-Path $pdb) { Copy-Item $pdb $out }
        }
    }

    # 古い exe を置いていないかを目で確かめられるように、ビルドした日時を出す
    Write-Host ("{0,-8} ゲーム {1} / サーバー {2}" -f $Configuration, (Get-Item $clientExe).LastWriteTime, (Get-Item $serverExe).LastWriteTime)
    Write-Host "         -> $out"
}

New-RunEnvironment "Debug" $true
New-RunEnvironment "Release" $false

Write-Host ""
Write-Host "できました。各フォルダーの DirectX113D.exe をダブルクリックすると、サーバーも一緒に起動します"
