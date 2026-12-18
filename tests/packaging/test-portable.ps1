#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $RuntimeDirectory,
    [Parameter(Mandatory)][string] $Evidence,
    [switch] $NativeUI
)
$ErrorActionPreference = 'Stop'
$base = (Get-Item -LiteralPath $RuntimeDirectory).FullName
$exe = Join-Path $base 'Compositor.exe'
if (Test-Path -LiteralPath "$base/Data") { throw 'Use a freshly extracted test copy, with no Data folder.' }
if (Test-Path -LiteralPath $Evidence) { throw 'Use a new evidence directory.' }
$run = (New-Item -ItemType Directory -Path $Evidence).FullName
function Invoke-EditorCheck([string[]] $Arguments, [switch] $Show) {
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $run
    if (!$Show) { $start.WindowStyle = 'Hidden' }
    $start.Environment['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    foreach ($key in 'QT_PLUGIN_PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','COMPOSITOR_UI_DEMO') {
        $null = $start.Environment.Remove($key)
    }
    foreach ($arg in $Arguments) { $start.ArgumentList.Add($arg) }
    $p = [Diagnostics.Process]::Start($start)
    try {
        if (!$p.WaitForExit(150000)) {
            $p.Kill()
            throw "Timed out running $Arguments"
        }
        if ($p.ExitCode -ne 0) { throw "Exit code $($p.ExitCode) running $Arguments" }
    } finally { $p.Dispose() }
    Write-Host "PASS $($Arguments[0])"
}
Invoke-EditorCheck @('--check-release-notes')
$ini = Join-Path $base 'Data/Compositor Windows/Compositor.ini'
if (!(Test-Path -LiteralPath "$base/Data/logs/compositor.log") -or
    (Test-Path -LiteralPath "$run/Data") -or
    (Get-Content -Raw -LiteralPath $ini) -notmatch '(?m)^automatic=false\s*$') {
    throw 'Portable settings, log directory or update defaults were incorrect.'
}
Write-Host 'PASS portable settings, relative path and update default'
$original = Get-Content -Raw -LiteralPath $ini
try {
    $original.Replace('automatic=false','automatic=true') | Set-Content -LiteralPath $ini -Encoding utf8NoBOM
    Invoke-EditorCheck @('--check-release-notes')
    if ((Get-Content -Raw -LiteralPath $ini) -notmatch '(?m)^automatic=true\s*$') { throw 'Lost the user preference.' }
} finally { Set-Content -LiteralPath $ini -Value $original -Encoding utf8NoBOM }
Write-Host 'PASS preserved update preference'
Invoke-EditorCheck @('--update-health-check')

# A minimal two-layer .comp modeled on the Mac project guide, with a Mac-only axis field.
Add-Type -AssemblyName System.Drawing
$project = Join-Path $run '参考线 测试.comp'
$null = New-Item -ItemType Directory -Path "$project/images" -Force
function New-ColorLayer([string] $Name, [Drawing.Color] $Color, [int] $W, [int] $H, [int] $X, [int] $Y) {
    $id = [Guid]::NewGuid().ToString('D').ToUpperInvariant()
    $pixels = [Drawing.Bitmap]::new($W,$H)
    $g = [Drawing.Graphics]::FromImage($pixels)
    try {
        $g.Clear($Color)
        $pixels.Save("$project/images/$id.png",[Drawing.Imaging.ImageFormat]::Png)
    } finally { $g.Dispose(); $pixels.Dispose() }
    return @{
        id=$id; name=$Name; imageFile="$id.png"; isVisible=$true; isGroup=$false
        opacity=1; blendMode='Normal'
        transform=@{origin=@($X,$Y); size=@($W,$H); rotation=0; flipX=$false; flipY=$false; sampling='High quality'}
    }
}
$bottom = New-ColorLayer '底层' ([Drawing.Color]::Blue) 32 24 0 0
$top = New-ColorLayer '半透明' ([Drawing.Color]::FromArgb(128,255,0,0)) 8 8 4 4
@{
    format='com.compositor.project'; version=24; colorSpace='sRGB'
    documentID=[Guid]::NewGuid().ToString('D').ToUpperInvariant(); width=32; height=24; resolution=72
    activeLayerID=$top.id; layers=@($bottom,$top)
    guides=@(@{id=[Guid]::NewGuid().ToString('D').ToUpperInvariant(); axis='vertical'; position=4})
} | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath "$project/manifest.json" -Encoding utf8NoBOM
$png = Join-Path $run '导出 image.png'
Invoke-EditorCheck @('--render-project',$project,'--output',$png)
$bitmap = [Drawing.Bitmap]::new($png)
try {
    $p = $bitmap.GetPixel(7,7)
    if ($bitmap.Width -ne 32 -or $bitmap.Height -ne 24 -or $bitmap.GetPixel(21,16).ToArgb() -ne [Drawing.Color]::Blue.ToArgb() -or
        $p.A -ne 255 -or [Math]::Abs([int]$p.R-128) -gt 1 -or $p.G -ne 0 -or [Math]::Abs([int]$p.B-127) -gt 1) {
        throw "Unexpected exported colors or dimensions. Center $p"
    }
} finally { $bitmap.Dispose() }
Write-Host 'PASS .comp v24, Unicode paths, alpha composition and PNG pixel check'
if ($NativeUI) {
    $dir = Join-Path $run 'native'
    Invoke-EditorCheck @('--warp','--ui-test','--evidence',$dir) -Show
    $report = Get-Content -LiteralPath "$dir/native-ui.json" -Raw | ConvertFrom-Json
    if ($report.status -ne 'passed') { throw 'Native test failed.' }
    Write-Host "PASS $($report.checks.Count) native workflow checks via D3D11 WARP"
    Invoke-EditorCheck @('--render-project',"$dir/Project 実証 test.comp",'--output',"$run/reopened.png")
    if (!(Test-Path -LiteralPath "$run/reopened.png")) { throw 'Missing export from saved project.' }
}
