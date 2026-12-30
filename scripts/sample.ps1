param([string]$OutputDirectory = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\sample'))

# Synthetic volume only. Do not open a device, format a drive or remove real files.
$ErrorActionPreference = 'Stop'
$directory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$imagePath = Join-Path $directory 'Kaelo-FAT16.img'
$listPath = Join-Path $directory 'SHA256SUMS.txt'
foreach ($path in $imagePath, $listPath) {
    if (Test-Path -LiteralPath $path) { throw "Already exists. Choose another -OutputDirectory. $path" }
}

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.IO.Compression
$utf8 = [Text.UTF8Encoding]::new($false)
$ascii = [Text.Encoding]::ASCII
$image = [byte[]]::new(4MB)
$hashes = [Text.StringBuilder]::new()

function Write-SampleFile([string]$Path, [byte[]]$Data) {
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
    try { $stream.Write($Data, 0, $Data.Length) } finally { $stream.Dispose() }
    Write-Output $Path
}

function New-TestPattern([bool]$Checker) {
    $pixels = [Drawing.Bitmap]::new(320, 192)
    $graphics = [Drawing.Graphics]::FromImage($pixels)
    $stream = [IO.MemoryStream]::new()
    try {
        if ($Checker) {
            $graphics.Clear([Drawing.Color]::AliceBlue)
            for ($row = 0; $row -lt 6; $row++) {
                for ($col = $row % 2; $col -lt 10; $col += 2) {
                    $graphics.FillRectangle([Drawing.Brushes]::RoyalBlue, $col * 32, $row * 32, 32, 32)
                }
            }
            $pixels.Save($stream, [Drawing.Imaging.ImageFormat]::Gif)
        } else {
            $bars = 'White','Gold','Cyan','LimeGreen','Magenta','Crimson','RoyalBlue','MidnightBlue'
            for ($i = 0; $i -lt $bars.Length; $i++) {
                $graphics.FillRectangle([Drawing.Brushes]::($bars[$i]), $i * 40, 0, 40, 192)
            }
            $pixels.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
        }
        return ,$stream.ToArray()
    } finally { $graphics.Dispose(); $pixels.Dispose(); $stream.Dispose() }
}

# 8192 sectors of 512 bytes. One reserved sector, two 32-sector FATs,
# 512 root entries, then a heap of 8095 single-sector clusters.
$image[0] = 0xeb
$image[1] = 0x3c
$image[2] = 0x90
$ascii.GetBytes('MSDOS5.0').CopyTo($image, 3)
$image[12] = 2
$image[13] = $image[14] = 1
$image[16] = $image[18] = 2
$image[20] = $image[22] = 32
$image[21] = 0xf8
$image[24] = 63
$image[26] = 255
$image[36] = 0x80
$image[38] = 0x29
$ascii.GetBytes('KA01KAELO DEMO FAT16   ').CopyTo($image, 39)
$image[510] = 0x55
$image[511] = 0xaa
foreach ($sector in 1, 33) {
    ([byte[]](0xf8, 0xff, 0xff, 0xff)).CopyTo($image, $sector * 512)
}

function Add-DeletedEntry([int]$Slot, [string]$Name, [string]$Alias, [byte[]]$Data) {
    # Each fixture has a single UTF-16 VFAT slot and its short alias. The
    # original clusters are consecutive and now marked free in both FATs.
    if ($Name.Length -gt 12 -or $Alias.Length -ne 11 -or $Data.Length -gt 512KB) {
        throw 'Sample exceeds its reserved size.'
    }
    $cluster = 2 + $Slot * 1024
    $lfn = 65 * 512 + $Slot * 64
    $entry = $lfn + 32
    $sum = 0
    foreach ($b in $ascii.GetBytes($Alias)) {
        $sum = ((($sum -shr 1) -bor ($sum -shl 7)) + $b) -band 255
    }
    $image[$lfn + 11] = 0x0f
    $image[$lfn + 13] = $sum
    $chars = ($Name + [char]0).PadRight(13, [char]0xffff)
    $n = 0
    foreach ($pos in 1,3,5,7,9,14,16,18,20,22,24,28,30) {
        [BitConverter]::GetBytes($chars[$n++]).CopyTo($image, $lfn + $pos)
    }
    $ascii.GetBytes($Alias).CopyTo($image, $entry)
    $image[$lfn] = $image[$entry] = 0xe5
    $image[$entry + 11] = 0x20
    [BitConverter]::GetBytes([uint16]0x5c21).CopyTo($image, $entry + 24)
    [BitConverter]::GetBytes([uint16]$cluster).CopyTo($image, $entry + 26)
    [BitConverter]::GetBytes($Data.Length).CopyTo($image, $entry + 28)
    $Data.CopyTo($image, (97 + $cluster - 2) * 512)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hex = [BitConverter]::ToString($sha.ComputeHash($Data)).Replace('-', '').ToLowerInvariant() }
    finally { $sha.Dispose() }
    [void]$hashes.AppendLine("$hex  $Name")
}

$note = $utf8.GetBytes("Kaelo 数据恢复测试`r`n这段文字来自模拟删除的文件。请将恢复副本的 SHA-256 与清单对照。`r`n")
Add-DeletedEntry 0 '恢复测试说明.txt' 'README  TXT' $note
Add-DeletedEntry 1 '色彩样本.png' 'PALETTE PNG' (New-TestPattern $false)
Add-DeletedEntry 2 '方格图案.gif' 'CHECKER GIF' (New-TestPattern $true)
$buffer = [IO.MemoryStream]::new()
try {
    $zip = [IO.Compression.ZipArchive]::new($buffer, [IO.Compression.ZipArchiveMode]::Create, $true)
    try {
        $entry = $zip.CreateEntry('readme.txt')
        $entry.LastWriteTime = [DateTimeOffset]::new(2026, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
        $content = $entry.Open()
        try { $content.Write($note, 0, $note.Length) } finally { $content.Dispose() }
    } finally { $zip.Dispose() }
    Add-DeletedEntry 3 '测试资料.zip' 'ARCHIVE ZIP' $buffer.ToArray()
} finally { $buffer.Dispose() }

[void][IO.Directory]::CreateDirectory($directory)
Write-SampleFile $imagePath $image
Write-SampleFile $listPath $utf8.GetBytes($hashes.ToString())
