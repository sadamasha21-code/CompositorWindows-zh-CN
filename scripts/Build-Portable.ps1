#requires -Version 7.0
# Run from a clean copy of this source, with a matching extracted 1.6.6 runtime.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $RuntimeDirectory,
    [Parameter(Mandatory)][string] $Python,
    [string] $Sdk = '10.0.22621.0',
    [ValidateRange(1,8)][int] $Jobs = 2,
    [string] $BuildDirectory
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$runtime = (Get-Item -LiteralPath $RuntimeDirectory).FullName
$pythonPath = (Get-Item -LiteralPath $Python).FullName
$cmake = (Get-Command cmake.exe -CommandType Application).Source
if (!$BuildDirectory) { $BuildDirectory = Join-Path $root 'build/portable' }
$build = [IO.Path]::GetFullPath($BuildDirectory)
$cache = Join-Path $root 'dependencies/downloads'
$qt = Join-Path $root 'dependencies/qt'
$native = Join-Path $root 'dependencies/imaging'
$lock = Get-Content -LiteralPath "$root/dependencies.lock.json" -Raw | ConvertFrom-Json
$null = New-Item -ItemType Directory -Path "$cache/hdr","$cache/native" -Force
foreach ($name in 'openexr','imath','libdeflate') {
    Copy-Item -LiteralPath "$runtime/sources/$name-source.tar.gz" -Destination "$cache/hdr/$name.tar.gz" -Force
}
Copy-Item -LiteralPath "$runtime/sources/libjpeg-turbo-source.tar.gz" -Destination "$cache/libjpeg-turbo-3.2.1.tar.gz" -Force
$imaging = Get-Content -LiteralPath "$native/lock.json" -Raw | ConvertFrom-Json
foreach ($repo in $imaging.repositories) {
    Copy-Item -LiteralPath "$runtime/sources/$($repo.name)-$($repo.version)-source.tar" -Destination "$cache/native" -Force
}
if (!(Test-Path -LiteralPath "$qt/lib/cmake/Qt6/Qt6Config.cmake")) {
    $archive = "$cache/qtbase.7z"
    if (!(Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest -Uri $lock.qt.url -OutFile $archive
    }
    if ((Get-FileHash -LiteralPath $archive).Hash -ine $lock.qt.sha256) { throw 'Qt archive hash mismatch.' }
    $null = New-Item -ItemType Directory -Force -Path $qt
    Push-Location $qt
    try {
        & $cmake -E tar xf $archive
        if ($LASTEXITCODE) { throw 'Qt extraction failed.' }
        "[Paths]" + [Environment]::NewLine + "Prefix=.." | Set-Content -LiteralPath bin/qt.conf -Encoding ascii
    } finally { Pop-Location }
}
if (!(Test-Path -LiteralPath "$native/install/lib/libraw.lib") -or
    !(Test-Path -LiteralPath "$native/install/lib/heif.lib") -or
    !(Test-Path -LiteralPath "$native/install/lib/de265.lib") -or
    !(Test-Path -LiteralPath "$native/onnxruntime-win-x64-1.30.0/lib/onnxruntime.lib")) {
    & "$PSScriptRoot/Prepare-Imaging.ps1" -Cache "$cache/native" -Parallel $Jobs
}
& "$PSScriptRoot/restore-imaging-runtime.ps1" -RuntimeDirectory $runtime | Out-Null
Push-Location $root
try {
    & $cmake --preset windows-x64-release -B $build "-DCMAKE_SYSTEM_VERSION=$Sdk" "-DPython3_EXECUTABLE=$pythonPath" -DCOMPOSITOR_PORTABLE=ON -DCMAKE_CXX_SCAN_FOR_MODULES=OFF "-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /GR /EHsc /MP$Jobs"
    if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
    & $cmake --build $build --config Release --target Compositor --parallel 1 -- /nodeReuse:false /p:UseMultiToolTask=false
    if ($LASTEXITCODE) { throw 'Compositor build failed.' }
    Write-Host "Built $build/Release/Compositor.exe"
} finally { Pop-Location }
