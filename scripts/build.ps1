param([switch]$Test, [string]$Target = "Kaelo")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ([Environment]::GetFolderPath("ProgramFilesX86")) "Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw "MSVC x64 is required." }
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
$env:VSLANG = '1033'
Push-Location -LiteralPath $root
try {
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
    if ($LASTEXITCODE) { throw "CMake configuration failed." }
    if ($Test) { $Target = "all" }
    cmake --build build --target $Target --parallel 8
    if ($LASTEXITCODE) { throw "Build failed." }
    if ($Test) {
        ctest --test-dir build --output-on-failure --no-tests=error
        if ($LASTEXITCODE) { throw "Tests failed." }
    }
    if ($Target -in 'Kaelo','all') {
        New-Item -ItemType Directory -Path dist -Force | Out-Null
        Copy-Item -LiteralPath build\Kaelo.exe -Destination dist\Kaelo.exe -Force
        $sum = (Get-FileHash -LiteralPath dist\Kaelo.exe -Algorithm SHA256).Hash.ToLowerInvariant()
        Set-Content -LiteralPath dist\Kaelo.exe.sha256 -Value "$sum  Kaelo.exe" -Encoding ascii
        Write-Output "$root\dist\Kaelo.exe  $sum"
    }
} finally { Pop-Location }
