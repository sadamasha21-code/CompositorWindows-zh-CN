#requires -Version 7.0
# Build the native headers and libraries only. Use restore-imaging-runtime.ps1
# separately with the matching portable release for the four runtime DLLs.
[CmdletBinding()]
param(
    [string] $SourceRoot = (Split-Path $PSScriptRoot -Parent),
    [string] $Cache,
    [string] $LibRawRecipe,
    [string] $VsRoot,
    [int] $Parallel = 6
)
$ErrorActionPreference = 'Stop'
$SourceRoot = (Get-Item -LiteralPath $SourceRoot).FullName
$dependency = Join-Path $SourceRoot 'dependencies/imaging'
$lock = Get-Content -LiteralPath (Join-Path $dependency 'lock.json') -Raw | ConvertFrom-Json
if (!$Cache) { $Cache = Join-Path $dependency 'cache' }
if (!$LibRawRecipe) { $LibRawRecipe = Join-Path $SourceRoot 'scripts/libraw' }
if (!$VsRoot) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $VsRoot = & $vswhere -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
    if (!$VsRoot) { throw 'Visual Studio 2022 C++ tools are required.' }
}
$Cache = (New-Item -ItemType Directory -Force -Path $Cache).FullName
$LibRawRecipe = (Get-Item -LiteralPath $LibRawRecipe).FullName
$cmake = Join-Path $VsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
$ninja = Join-Path $VsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe'
$prefix = Join-Path $Cache 'stage'

function Assert-PinnedArtifact([string] $Path, [string] $Expected) {
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ine $Expected) {
        throw "Pinned artifact mismatch: $Path"
    }
}

# Reuse the matching *-source.tar files from the portable sources directory
# if present in Cache. Otherwise reproduce them from the locked commits.
foreach ($repo in $lock.repositories) {
    $archive = Join-Path $Cache "$($repo.name)-$($repo.version)-source.tar"
    if (!(Test-Path -LiteralPath $archive)) {
        $checkout = Join-Path $Cache "$($repo.name)-checkout"
        if (!(Test-Path -LiteralPath $checkout)) {
            & git -c core.autocrlf=false clone --depth 1 --branch $repo.tag $repo.url $checkout
            if ($LASTEXITCODE) { throw "Clone failed: $($repo.url)" }
        }
        $revision = & git -C $checkout rev-parse HEAD
        if ($LASTEXITCODE -or $revision -ne $repo.commit) { throw "Unexpected commit for $($repo.name)" }
        & git -C $checkout archive --format=tar "-o$archive" HEAD
        if ($LASTEXITCODE) { throw "git archive failed for $($repo.name)" }
    }
    Assert-PinnedArtifact $archive $repo.source_archive_sha256
    $source = Join-Path $Cache "$($repo.name)-src"
    New-Item -ItemType Directory -Force -Path $source | Out-Null
    & tar.exe -xf $archive -C $source
    if ($LASTEXITCODE) { throw "Cannot extract $archive" }
}

$asset = $lock.assets | Where-Object { $_.path -like '*/onnxruntime-win-x64-*.zip' }
$zip = Join-Path $Cache ([IO.Path]::GetFileName($asset.path))
if (!(Test-Path -LiteralPath $zip)) {
    $partial = "$zip.part"
    & curl.exe -fLsS --retry 5 --retry-all-errors -C - -o $partial $asset.url
    if ($LASTEXITCODE) { throw "Cannot download $($asset.url)" }
    Assert-PinnedArtifact $partial $asset.sha256
    Move-Item -LiteralPath $partial -Destination $zip
}
Assert-PinnedArtifact $zip $asset.sha256
$ort = [IO.Path]::GetFileNameWithoutExtension($zip)
Expand-Archive -LiteralPath $zip -DestinationPath $Cache -Force
New-Item -ItemType Directory -Path "$dependency/$ort/lib" -Force | Out-Null
Copy-Item -LiteralPath "$Cache/$ort/include" -Destination "$dependency/$ort" -Recurse -Force
Copy-Item -LiteralPath "$Cache/$ort/lib/onnxruntime.lib" -Destination "$dependency/$ort/lib" -Force

& (Join-Path $VsRoot 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
function Build-ImagingLibrary([string] $Name, [string[]] $Options, [string] $Source = '') {
    if (!$Source) { $Source = Join-Path $Cache "$Name-src" }
    $build = Join-Path $Cache "$Name-ninja"
    & $cmake -S $Source -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCMAKE_PREFIX_PATH=$prefix" -DBUILD_SHARED_LIBS=ON @Options
    if ($LASTEXITCODE) { throw "$Name configuration failed" }
    & $cmake --build $build --parallel $Parallel
    if ($LASTEXITCODE) { throw "$Name build failed" }
    & $cmake --install $build
    if ($LASTEXITCODE) { throw "$Name install failed" }
}

Build-ImagingLibrary 'libde265' @('-DENABLE_DECODER=OFF','-DENABLE_ENCODER=OFF','-DENABLE_SDL=OFF')
Build-ImagingLibrary 'LibRaw' @("-DLIBRAW_SOURCE=$(Join-Path $Cache 'LibRaw-src')") $LibRawRecipe
Build-ImagingLibrary 'libheif' @('-DENABLE_PLUGIN_LOADING=OFF','-DWITH_LIBDE265=ON','-DWITH_LIBDE265_PLUGIN=OFF','-DWITH_X265=OFF','-DWITH_X264=OFF','-DWITH_OpenH264_DECODER=OFF','-DWITH_AOM_DECODER=OFF','-DWITH_AOM_ENCODER=OFF','-DWITH_LIBSHARPYUV=OFF','-DWITH_GDK_PIXBUF=OFF','-DWITH_EXAMPLES=OFF','-DBUILD_TESTING=OFF','-DBUILD_DOCUMENTATION=OFF')

New-Item -ItemType Directory -Path "$dependency/install/lib" -Force | Out-Null
Copy-Item -LiteralPath "$prefix/include" -Destination "$dependency/install" -Recurse -Force
foreach ($library in 'de265','heif','libraw') {
    Copy-Item -LiteralPath "$prefix/lib/$library.lib" -Destination "$dependency/install/lib" -Force
}
Write-Host 'Native imaging headers and libraries are ready.'
