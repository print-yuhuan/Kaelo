using namespace System.Drawing
using namespace System.Drawing.Drawing2D
using namespace System.IO

param([ValidateSet("A","G")][string]$First = "A")

# Run after building icon_tool. Every preview uses its own native PNG frame.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$tool = Join-Path $root 'build\icon_tool.exe'
$output = Join-Path $root 'dist\icons'
$sheet = if ($First -eq 'G') { 'icons-2.png' } else { 'icons.png' }
$preview = Join-Path $root "docs\screenshots\$sheet"
if (!(Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Missing $tool" }
[void][Directory]::CreateDirectory($output)
[void][Directory]::CreateDirectory([Path]::GetDirectoryName($preview))
Add-Type -AssemblyName System.Drawing

function Draw-IconFrame([byte[]]$Ico, [int]$Size, [int]$X, [int]$Y) {
    $count = [BitConverter]::ToUInt16($Ico, 4)
    for ($i = 0; $i -lt $count; $i++) {
        $entry = 6 + 16 * $i
        if ($Ico[$entry] -ne $Size -or $Ico[$entry + 1] -ne $Size) { continue }
        $length = [BitConverter]::ToInt32($Ico, $entry + 8)
        $offset = [BitConverter]::ToInt32($Ico, $entry + 12)
        $stream = [MemoryStream]::new($Ico, $offset, $length, $false)
        try {
            $frame = [Image]::FromStream($stream)
            try {
                if ($frame.RawFormat.Guid -ne [System.Drawing.Imaging.ImageFormat]::Png.Guid -or
                    $frame.Width -ne $Size -or $frame.Height -ne $Size) {
                    throw "Invalid $Size px icon frame"
                }
                $canvas.DrawImageUnscaled($frame, $X, $Y)
            } finally { $frame.Dispose() }
        } finally { $stream.Dispose() }
        return
    }
    throw "Missing $Size px icon frame"
}

function Draw-RoundedPanel([Brush]$Brush, [int]$X, [int]$Y, [int]$W, [int]$H, [int]$Radius) {
    $path = [GraphicsPath]::new()
    $d = 2 * $Radius
    try {
        $path.AddArc($X, $Y, $d, $d, 180, 90)
        $path.AddArc($X + $W - $d, $Y, $d, $d, 270, 90)
        $path.AddArc($X + $W - $d, $Y + $H - $d, $d, $d, 0, 90)
        $path.AddArc($X, $Y + $H - $d, $d, $d, 90, 90)
        $path.CloseFigure()
        $canvas.FillPath($Brush, $path)
    } finally { $path.Dispose() }
}

function Draw-Caption([string]$Label, [Font]$Font, [Brush]$Brush, [int]$X, [int]$Y,
                      [int]$W, [int]$H, [StringAlignment]$Align = 'Near') {
    $format.Alignment = $Align
    $canvas.DrawString($Label, $Font, $Brush, [RectangleF]::new($X, $Y, $W, $H), $format)
}

$owned = [Collections.Generic.List[IDisposable]]::new()
function New-PreviewBrush([string]$ColorCode) {
    $brush = [SolidBrush]::new([ColorTranslator]::FromHtml($ColorCode))
    $owned.Add($brush)
    return $brush
}
function New-PreviewFont([int]$Size, [string]$Family = 'Segoe UI Semibold') {
    $font = [Font]::new($Family, $Size, [FontStyle]::Regular, [GraphicsUnit]::Pixel)
    $owned.Add($font)
    return $font
}

try {
    $bitmap = [Bitmap]::new(1024, 600)
    $owned.Add($bitmap)
    $canvas = [Graphics]::FromImage($bitmap)
    $owned.Add($canvas)
    $canvas.Clear([ColorTranslator]::FromHtml('#F2F5FA'))
    $canvas.SmoothingMode = [SmoothingMode]::AntiAlias
    $canvas.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $format = [StringFormat]::new()
    $owned.Add($format)
    $format.LineAlignment = [StringAlignment]::Center
    $format.FormatFlags = [StringFormatFlags]::NoWrap

    $ink = New-PreviewBrush '#172743'
    $subtle = New-PreviewBrush '#546680'
    $blue = New-PreviewBrush '#335BC0'
    $tint = New-PreviewBrush '#EBF1FF'
    $shadow = New-PreviewBrush '#E2E8F2'
    $rule = New-PreviewBrush '#E8EDF4'
    $letter = New-PreviewFont 20
    $large = New-PreviewFont 18
    $medium = New-PreviewFont 15
    $small = New-PreviewFont 13
    Draw-Caption 'Kaelo' (New-PreviewFont 32) $ink 24 13 100 58
    Draw-Caption '应用图标' (New-PreviewFont 20 'Microsoft YaHei UI') $subtle 124 16 200 58
    Draw-Caption '主图 128 px      下排 40 / 24 / 16 px' (New-PreviewFont 15 'Microsoft YaHei UI') $subtle 568 16 430 58 Far

    for ($i = 0; $i -lt 6; $i++) {
        $id = [char]([int][char]$First + $i)
        $svg = Join-Path $root "assets\icons\Kaelo-$id.svg"
        $ico = Join-Path $output "Kaelo-$id.ico"
        & $tool $svg $ico
        if ($LASTEXITCODE) { throw "Failed to build $ico" }
        $data = [File]::ReadAllBytes($ico)
        $x = 28 + ($i % 3) * 328
        $y = 86 + [int][Math]::Floor($i / 3) * 251
        Draw-RoundedPanel $shadow $x ($y + 2) 312 235 18
        Draw-RoundedPanel ([Brushes]::White) $x $y 312 235 18
        Draw-RoundedPanel $tint ($x + 17) ($y + 17) 34 34 10
        Draw-Caption $id $letter $blue ($x + 17) ($y + 16) 34 34 Center
        Draw-IconFrame $data 128 ($x + 92) ($y + 18)
        $canvas.FillRectangle($rule, $x + 18, $y + 164, 276, 1)

        Draw-IconFrame $data 40 ($x + 17) ($y + 180)
        Draw-Caption 'Kaelo' $large $ink ($x + 62) ($y + 180) 62 40
        Draw-IconFrame $data 24 ($x + 133) ($y + 188)
        Draw-Caption 'Kaelo' $medium $ink ($x + 161) ($y + 180) 54 40
        Draw-IconFrame $data 16 ($x + 231) ($y + 192)
        Draw-Caption 'Kaelo' $small $ink ($x + 251) ($y + 180) 50 40
    }
    $bitmap.Save($preview, [System.Drawing.Imaging.ImageFormat]::Png)
    Write-Output $preview
} finally {
    for ($i = $owned.Count - 1; $i -ge 0; $i--) { $owned[$i].Dispose() }
}
