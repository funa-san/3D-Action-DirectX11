# 他の PC に渡すためのフォルダーを作る
#
# 先に Visual Studio で DirectX113D と DriftGameServer を「Release | x64」でビルドしておく。
# Linux 用のサーバーは、WSL に g++ があればここでビルドする（無ければ飛ばす）。
#
#   powershell -ExecutionPolicy Bypass -File tools\make_dist.ps1 -ServerIp 203.0.113.10
#
# できるもの（dist\ の下）
#   DriftRacing\          ゲーム本体（DirectX113D.exe と Asset）。フォルダーごと渡して、exe をダブルクリックで起動
#   Server-Windows\       Windows 用のサーバー
#   Server-Linux\         Linux 用のサーバー（1ファイル。標準ライブラリを中に入れてあるので、そのまま置いて動く）
param(
    [string]$ServerIp = "",  # 渡した先がつなぐサーバーの IP（空なら network.json のまま）
    [string]$OutDir = "dist"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$release = Join-Path $root "x64\Release"
$out = Join-Path $root $OutDir

$clientExe = Join-Path $release "DirectX113D.exe"
$serverExe = Join-Path $release "DriftGameServer.exe"
foreach ($exe in @($clientExe, $serverExe)) {
    if (-not (Test-Path $exe)) { throw "$exe がありません。Visual Studio で Release | x64 をビルドしてください" }
}

# 古い Release の exe を渡さないように、最終更新日時を出して目で確かめられるようにする
Write-Host "クライアント: $((Get-Item $clientExe).LastWriteTime)"
Write-Host "サーバー    : $((Get-Item $serverExe).LastWriteTime)"

if (Test-Path $out) { Remove-Item $out -Recurse -Force }

# ---- ゲーム本体 ----
# 画像・音・シェーダー・設定は、起動した場所（ダブルクリックなら exe のフォルダー）からの相対パス Asset\ で読む
$game = Join-Path $out "DriftRacing"
New-Item -ItemType Directory -Force $game | Out-Null
Copy-Item $clientExe $game
Copy-Item (Join-Path $root "DirectX113D\Asset") (Join-Path $game "Asset") -Recurse

# つなぐ先を書き換える（JSON を読み直して書くと、ほかの値の並びや書き方が変わるので、serverIp の行だけ置き換える）
if ($ServerIp -ne "") {
    $netJson = Join-Path $game "Asset\Config\network.json"
    $text = Get-Content $netJson -Raw -Encoding UTF8
    $text = $text -replace '"serverIp"\s*:\s*"[^"]*"', ('"serverIp": "' + $ServerIp + '"')
    [System.IO.File]::WriteAllText($netJson, $text, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "つなぐ先: $ServerIp"
}

# ---- Windows 用のサーバー ----
$winServer = Join-Path $out "Server-Windows"
New-Item -ItemType Directory -Force $winServer | Out-Null
Copy-Item $serverExe $winServer

# ---- Linux 用のサーバー ----
$linuxServer = Join-Path $out "Server-Linux"
New-Item -ItemType Directory -Force $linuxServer | Out-Null
$wsl = Get-Command wsl.exe -ErrorAction SilentlyContinue
if ($wsl) {
    # Windows のパスを WSL のパスに直す（C:\Users\... → /mnt/c/Users/...）
    $toWsl = { param($p) "/mnt/" + $p.Substring(0, 1).ToLower() + ($p.Substring(2) -replace '\\', '/') }
    $src = & $toWsl (Join-Path $root "DriftGameServer")
    $dst = & $toWsl (Join-Path $linuxServer "DriftGameServer")
    # サーバーのファイルはフォルダーに分けてあるので、下のフォルダーの .cpp も全部入れる
    wsl.exe -e bash -c "cd '$src' && g++ -std=c++20 -O2 -I. -I../Shared `$(find . -name '*.cpp') ../Shared/*.cpp -static-libstdc++ -static-libgcc -o '$dst'"
    if ($LASTEXITCODE -ne 0) { Write-Warning "Linux 用のサーバーをビルドできませんでした（WSL に g++ が要ります）" }
} else {
    Write-Warning "WSL が無いので、Linux 用のサーバーは作りませんでした（Linux の上で DriftGameServer\CMakeLists.txt からビルドできます）"
}

Write-Host ""
Write-Host "できました: $out"
Write-Host "渡す先の PC で要るもの: Visual C++ 再頒布可能パッケージ（x64）。入っていないと MSVCP140.dll が無いと出て起動しません"
