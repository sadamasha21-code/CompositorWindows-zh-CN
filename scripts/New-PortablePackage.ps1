#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $RuntimeDirectory,
    [Parameter(Mandatory)][string] $Executable,
    [Parameter(Mandatory)][string] $Destination,
    [string] $ExampleDirectory
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$runtime = (Get-Item -LiteralPath $RuntimeDirectory).FullName
$binary = Get-Item -LiteralPath $Executable
if ($binary.VersionInfo.FileDescription -notlike '*Portable (custom build)*') { throw 'Provide the new portable executable.' }
$folder = 'Compositor-PSD-zh-CN'
$dest = [IO.Path]::GetFullPath($Destination)
$payload = Join-Path $dest $folder
$zip = Join-Path $dest 'Compositor-1.6.6-Windows-x64-zh-CN-PSD-Portable.zip'
if ((Test-Path -LiteralPath $payload) -or (Test-Path -LiteralPath $zip)) { throw 'Please choose an empty destination.' }

# Use the runtime from the pinned release, excluding the original executable, configuration and user files.
$null = New-Item -ItemType Directory -Path "$payload/sources" -Force
foreach ($dir in 'generic','imageformats','licenses','models','networkinformation','platforms','shaders','styles','tls') {
    Copy-Item -LiteralPath "$runtime/$dir" -Destination $payload -Recurse
}
foreach ($file in 'concrt140','d3dcompiler_47','dxcompiler','dxil','heif','libde265','msvcp140_1','msvcp140_2','msvcp140_atomic_wait','msvcp140_codecvt_ids','msvcp140','onnxruntime_providers_shared','onnxruntime','Qt6Core','Qt6Gui','Qt6Network','Qt6Test','Qt6Widgets','vccorlib140','vcruntime140_1','vcruntime140_threads','vcruntime140') {
    Copy-Item -LiteralPath "$runtime/$file.dll" -Destination $payload
}
foreach ($file in 'imath-source.tar.gz','libde265-1.1.3-source.tar','libdeflate-source.tar.gz','libheif-1.23.4-source.tar','libjpeg-turbo-source.tar.gz','LibRaw-0.22.2-source.tar','openexr-source.tar.gz','qtbase-everywhere-src-6.8.3.tar.xz') {
    Copy-Item -LiteralPath "$runtime/sources/$file" -Destination "$payload/sources"
}
Copy-Item -LiteralPath $binary.FullName -Destination "$payload/Compositor.exe"
Copy-Item -LiteralPath "$root/docs/Portable-zh-CN.txt" -Destination "$payload/使用说明.txt"
Copy-Item -LiteralPath "$root/docs/user-guide.md" -Destination "$payload/USER-GUIDE.md"
Copy-Item -LiteralPath "$root/docs/release-notes.md" -Destination "$payload/RELEASE-NOTES.md"
Copy-Item -LiteralPath "$root/KNOWN-ISSUES.md" -Destination $payload
Copy-Item -LiteralPath "$runtime/release-policy.json" -Destination $payload
if ($ExampleDirectory) {
    $null = New-Item -ItemType Directory -Path "$payload/示例"
    Copy-Item -LiteralPath "$ExampleDirectory/潮汐.comp" -Destination "$payload/示例" -Recurse
    Copy-Item -LiteralPath "$ExampleDirectory/潮汐.psd" -Destination "$payload/示例"
}

# Explicit source directories keep build files, local settings and the development SDK out of the archive.
$sourceZip = Join-Path $payload 'sources/CompositorWindows-source.zip'
$source = [IO.Compression.ZipFile]::Open($sourceZip,'Create')
try {
    $items = @('assets','demo','docs','reference','scripts','shaders','src','tests','dependencies/packaging','locales/zh_CN.tsv',
        'dependencies/imaging/lock.json','dependencies/imaging/model-requirements.hashes.txt',
        'AGENTS.md','BUILD-PORTABLE.md','CMakeLists.txt','CMakePresets.json','CONTRIBUTING.md',
        'dependencies.lock.json','KNOWN-ISSUES.md','LICENSE','PROGRESS.md','README.md','VALIDATION.md')
    foreach ($item in $items) {
        $path = Join-Path $root $item
        $files = if (Test-Path -LiteralPath $path -PathType Container) {
            Get-ChildItem -LiteralPath $path -File -Recurse | Where-Object { $_.FullName -notmatch '[/\\]__pycache__[/\\]' }
        } else { Get-Item -LiteralPath $path }
        foreach ($file in $files) {
            $relative = [IO.Path]::GetRelativePath($root,$file.FullName).Replace('\','/')
            $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($source,$file.FullName,$relative)
        }
    }
} finally { $source.Dispose() }
[IO.Compression.ZipFile]::CreateFromDirectory($payload,$zip,[IO.Compression.CompressionLevel]::Optimal,$true)
Get-FileHash -LiteralPath $zip,"$payload/Compositor.exe",$sourceZip

