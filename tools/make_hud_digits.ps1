<#
レース中の HUD の数字の画像（順位・周回・速度）を作るスクリプト。

画像の並び方（マスの数と大きさ）は前の画像と同じ。描くコード（LapRankHud・SpeedMeterHud・StandingsHud）は
マスの位置で切り取るので、画像を差し替えるだけで済む。

    powershell -ExecutionPolicy Bypass -File tools/make_hud_digits.ps1 [-OutDir 出力フォルダー] [見た目の引数]

Windows に入っているフォントと、.NET の System.Drawing だけで描く（Python などは要らない）。

作る画像
- ui2_rank.png         640x480。2x2 マスに「1ST」「2ND」「3RD」「4TH」
- ui2_lap_digits.png   384x128。横に「1」「2」「3」「/」
- ui2_speed_digits.png 800x112。横に「1」〜「9」「0」（コードで色を掛けて、赤や順位の色にする）

周回と速度の数字は白で描く。コードで色を掛けると、その色になる。
#>
param(
    [string]$OutDir = (Join-Path $PSScriptRoot '..\DirectX113D\Asset\Texture\UI2'),
    [string]$Font = 'Segoe UI Black',        # フォント（Windows に入っている名前）
    [string]$FontStyle = 'Italic',           # Regular / Italic / Bold など
    [float]$Shear = 0.06,                    # さらに足す傾き（上ほど右へ）
    [float]$Outline = 0,                     # 黒い縁の幅（0 で縁なし）
    [float]$Shadow = 4,                      # 右下に落とす影のずれ（0 で影なし）
    [ValidateSet('color', 'white')]
    [string]$RankNumber = 'color',           # 順位の大きな数字を、順位の色にするか白にするか
    [switch]$RankUnderline                   # 添え字の下に順位の色の線を引く
)

Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'

$Ink = [System.Drawing.Color]::FromArgb(255, 14, 16, 20)  # 縁の色（HudColors::INK と同じくらい）
$ShadowAlpha = 120                                         # 影の濃さ

function Rgb([int]$r, [int]$g, [int]$b) { [System.Drawing.Color]::FromArgb(255, $r, $g, $b) }

# 順位の色（上が明るく、下が少し濃い。HudColors::RANK と同じ色合い）
$RankGradients = @(
    @((Rgb 255 226 120), (Rgb 244 168 30)),   # 1位 金
    @((Rgb 246 248 252), (Rgb 176 188 204)),  # 2位 銀
    @((Rgb 255 186 128), (Rgb 214 112 50)),   # 3位 銅
    @((Rgb 200 206 216), (Rgb 128 136 150))   # 4位 灰
)
$RankSuffix = @('ST', 'ND', 'RD', 'TH')
$White = @((Rgb 255 255 255), (Rgb 226 230 236))

# 文字の形を作る。左上が (0,0) になるように動かして返す
function New-Glyph([string]$text, [float]$em) {
    $family = New-Object System.Drawing.FontFamily $Font
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddString($text, $family, [int][System.Drawing.FontStyle]$FontStyle, $em,
        (New-Object System.Drawing.PointF 0, 0), [System.Drawing.StringFormat]::GenericTypographic)
    if ($Shear -ne 0) {
        $m = New-Object System.Drawing.Drawing2D.Matrix
        $m.Shear(-$Shear, 0)
        $path.Transform($m)
    }
    $b = $path.GetBounds()
    $m2 = New-Object System.Drawing.Drawing2D.Matrix
    $m2.Translate(-$b.X, -$b.Y)
    $path.Transform($m2)
    return $path
}

# 影 → 縁 → 中身 の順に重ねて描く（outline と shadow は px）
function Draw-Glyph($g, $path, [float]$x, [float]$y, $colors, [float]$outline, [float]$shadow) {
    $state = $g.Save()
    $g.TranslateTransform($x, $y)
    $b = $path.GetBounds()

    if ($shadow -gt 0) {
        $g.TranslateTransform($shadow, $shadow)
        $sc = [System.Drawing.Color]::FromArgb($ShadowAlpha, 0, 0, 0)
        $g.FillPath((New-Object System.Drawing.SolidBrush $sc), $path)
        if ($outline -gt 0) {
            $sp = New-Object System.Drawing.Pen $sc, ($outline * 2)
            $sp.LineJoin = 'Round'
            $g.DrawPath($sp, $path)
        }
        $g.TranslateTransform(-$shadow, -$shadow)
    }
    if ($outline -gt 0) {
        $pen = New-Object System.Drawing.Pen $Ink, ($outline * 2)
        $pen.LineJoin = 'Round'
        $g.DrawPath($pen, $path)
    }
    $rect = New-Object System.Drawing.RectangleF $b.X, ($b.Y - 1), $b.Width, ($b.Height + 2)
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, $colors[0], $colors[1], 90.0
    $g.FillPath($brush, $path)
    $g.Restore($state)
}

# 平行四辺形（上の辺が右へずれた斜めの帯）を塗る
function Fill-Slant($g, [float]$x, [float]$y, [float]$w, [float]$h, $color) {
    $k = $h * 0.25
    $pts = [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF ($x + $k), $y), (New-Object System.Drawing.PointF ($x + $w + $k), $y),
        (New-Object System.Drawing.PointF ($x + $w), ($y + $h)), (New-Object System.Drawing.PointF $x, ($y + $h)))
    $g.FillPolygon((New-Object System.Drawing.SolidBrush $color), $pts)
}

# PNG を保存する。Documents の中へ直接保存すると GDI+ が失敗することがあるので、一時フォルダーに保存してからコピーする
function Save-Png($bmp, [string]$file) {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) $file
    $bmp.Save($tmp, [System.Drawing.Imaging.ImageFormat]::Png)
    Copy-Item $tmp (Join-Path $OutDir $file) -Force
    Remove-Item $tmp
}

function New-Canvas([int]$w, [int]$h) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.PixelOffsetMode = 'HighQuality'
    $g.Clear([System.Drawing.Color]::Transparent)
    return @($bmp, $g)
}

# 文字の高さ（「8」の高さ）が glyphH px になる大きさを探す
function Find-Em([float]$glyphH) {
    $p = New-Glyph '8' 100
    return 100 * $glyphH / $p.GetBounds().Height
}

# 白い数字を横に並べた画像。1文字ずつマスの真ん中に置く。
# はみ出す字がある時は、全部の字を同じ倍率で縮める（字ごとに縮めると、幅の広い字だけ小さくなって高さがそろわない）
function Save-DigitStrip([string]$chars, [int]$cellW, [int]$cellH, [float]$glyphH, [string]$file) {
    $bmp, $g = New-Canvas ($cellW * $chars.Length) $cellH
    $em = Find-Em $glyphH
    $margin = $Outline + $Shadow + 2

    # 倍率は数字だけで決める（「/」は幅が広いので、入れると数字まで小さくなる）
    $paths = @(); $s = 1.0
    for ($i = 0; $i -lt $chars.Length; $i++) {
        $p = New-Glyph $chars[$i] $em
        $paths += , $p
        if ($chars[$i] -match '\d') {
            $b = $p.GetBounds()
            $s = [Math]::Min($s, [Math]::Min(($cellW - $margin * 2) / $b.Width, ($cellH - $margin * 2) / $b.Height))
        }
    }

    for ($i = 0; $i -lt $chars.Length; $i++) {
        $p = $paths[$i]
        $b = $p.GetBounds()
        $si = [Math]::Min($s, [Math]::Min(($cellW - $margin * 2) / $b.Width, ($cellH - $margin * 2) / $b.Height))
        if ($si -lt 1.0) { $m = New-Object System.Drawing.Drawing2D.Matrix; $m.Scale($si, $si); $p.Transform($m) }
        $b = $p.GetBounds()
        $x = $i * $cellW + ($cellW - $b.Width) / 2 - $Shadow / 2
        $y = ($cellH - $b.Height) / 2 - $Shadow / 2
        Draw-Glyph $g $p $x $y $White ($Outline * 0.8) ($Shadow * 0.75)
    }
    Save-Png $bmp $file
    $g.Dispose(); $bmp.Dispose()
}

# 「1ST」〜「4TH」を 2x2 に並べた画像。大きな数字の右上に小さな添え字。板が画面の右端に付くので、マスの右寄せ
function Save-RankSheet([int]$cellW = 320, [int]$cellH = 240) {
    $bmp, $g = New-Canvas ($cellW * 2) ($cellH * 2)
    $em = Find-Em 200
    for ($i = 0; $i -lt 4; $i++) {
        $num = New-Glyph ([string]($i + 1)) $em
        $suf = New-Glyph $RankSuffix[$i] ($em * 0.36)
        $nb = $num.GetBounds(); $sb = $suf.GetBounds()
        $gap = 6
        $pad = $Outline + $Shadow + 4
        $artW = $nb.Width + $gap + $sb.Width + $pad * 2
        $artH = $nb.Height + $pad * 2
        $s = [Math]::Min(1.0, [Math]::Min(($cellW - 16) / $artW, ($cellH - 12) / $artH))
        $cx = ($i % 2) * $cellW; $cy = [Math]::Floor($i / 2) * $cellH

        $numColors = if ($RankNumber -eq 'color') { $RankGradients[$i] } else { $White }
        $sufColors = if ($RankNumber -eq 'color') { $White } else { $RankGradients[$i] }

        $state = $g.Save()
        $g.TranslateTransform($cx + $cellW - 8 - $artW * $s, $cy + ($cellH - $artH * $s) / 2)
        $g.ScaleTransform($s, $s)
        Draw-Glyph $g $num $pad $pad $numColors $Outline $Shadow
        # 添え字は数字の上の端にそろえる。斜体なので上ほど右に寄る
        $sx = $pad + $nb.Width + $gap - $nb.Height * 0.04
        Draw-Glyph $g $suf $sx ($pad + 2) $sufColors ($Outline * 0.7) ($Shadow * 0.7)
        if ($RankUnderline) {
            Fill-Slant $g ($sx - 6) ($pad + $sb.Height + 12) ($sb.Width) 10 $RankGradients[$i][1]
        }
        $g.Restore($state)
    }
    Save-Png $bmp 'ui2_rank.png'
    $g.Dispose(); $bmp.Dispose()
}

$OutDir = (Resolve-Path $OutDir).Path
Save-RankSheet
Save-DigitStrip '123/' 96 128 92 'ui2_lap_digits.png'
Save-DigitStrip '1234567890' 80 112 82 'ui2_speed_digits.png'
Write-Output "書き出し先: $OutDir"
