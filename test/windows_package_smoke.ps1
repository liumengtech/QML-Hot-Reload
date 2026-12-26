param(
    [Parameter(Mandatory = $true)][string] $PackageDirectory,
    [Parameter(Mandatory = $true)][string] $LogDirectory
)
$ErrorActionPreference = 'Stop'
$executables = @(Get-ChildItem -LiteralPath $PackageDirectory -Recurse -File -Filter 'QHotReload-*.exe' |
    Where-Object { $_.Directory.Name -eq 'bin' })
if ($executables.Count -ne 1) {
    throw "Expected one packaged QHotReload executable, found $($executables.Count)"
}
$exe = $executables[0]
$bin = $exe.Directory.FullName
foreach ($required in @('rcc.exe', 'platforms\qwindows.dll')) {
    if (-not (Test-Path -LiteralPath (Join-Path $bin $required))) {
        throw "Missing packaged runtime file: $required"
    }
}
# Qt 5 can load both application-directory and qml-directory imports.
# Duplicate protected modules cannot be loaded from two different trees.
if (-not (Test-Path -LiteralPath (Join-Path $bin 'qml\QtQuick\qmldir')) -and
    -not (Test-Path -LiteralPath (Join-Path $bin 'qml\QtQuick.2\qmldir'))) {
    throw 'Canonical QtQuick QML import directory is missing'
}
foreach ($module in Get-ChildItem -LiteralPath (Join-Path $bin 'qml') -Directory) {
    if (Test-Path -LiteralPath (Join-Path $bin $module.Name)) {
        throw "Duplicate packaged QML module at bin/$($module.Name) and bin/qml/$($module.Name)"
    }
}
if (Get-ChildItem -LiteralPath (Join-Path $bin 'qml') -Recurse -File -Filter '*.obj') {
    throw 'Packaged QML imports must not include compiler object files'
}
if ((Test-Path -LiteralPath (Join-Path $bin 'resource_reload_test.exe')) -or
    (Test-Path -LiteralPath (Join-Path $bin 'preview_geometry_test.exe'))) {
    throw 'A unit-test executable must not be shipped in the package'
}

$packageRoot = $exe.Directory.Parent.FullName
$sourceRoot = Split-Path -Parent $PSScriptRoot
foreach ($document in @('LICENSE', 'THIRD-PARTY-NOTICES.txt', 'CHANGELOG.md', 'docs/RELEASE-CHECKLIST.md')) {
    $packaged = Join-Path $packageRoot $document
    $source = Join-Path $sourceRoot $document
    if (-not (Test-Path -LiteralPath $packaged)) { throw "Missing candidate document: $document" }
    if ((Get-FileHash -LiteralPath $packaged).Hash -ne (Get-FileHash -LiteralPath $source).Hash) {
        throw "Packaged document does not match source: $document"
    }
}
$info = Join-Path $packageRoot 'BUILD-INFO.txt'
if (-not (Test-Path -LiteralPath $info)) { throw 'Packaged build metadata missing' }
$expectedBuildInfo = (Get-Content -LiteralPath $info -Raw).Replace("`r`n", "`n").TrimEnd()
if ($env:GITHUB_SHA -and -not $expectedBuildInfo.Contains("commit=$env:GITHUB_SHA`nsource=clean")) {
    throw 'Packaged build does not match expected clean commit'
}
New-Item -ItemType Directory -Path $LogDirectory -Force | Out-Null
$project = Join-Path $env:RUNNER_TEMP ("qhr smoke " + [Guid]::NewGuid().ToString('N'))
$entryDirectory = Join-Path $project 'ui'
$moduleDirectory = Join-Path $project 'Demo/Widgets'
New-Item -ItemType Directory -Path $entryDirectory, $moduleDirectory -Force | Out-Null
$main = Join-Path $entryDirectory 'main # %.qml'
$badge = Join-Path $moduleDirectory 'Badge.qml'
$qrc = Join-Path $project 'resources.qrc'
$probe = Join-Path $project 'Probe.qml'
$stdout = Join-Path $LogDirectory 'preview.stdout.log'
$stderr = Join-Path $LogDirectory 'preview.stderr.log'
$utf8 = [System.Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllText($qrc, '<RCC><qresource prefix="/smoke"><file>Probe.qml</file></qresource></RCC>', $utf8)
[IO.File]::WriteAllText($probe, 'import QtQuick 2.5; Item { Component.onCompleted: console.log("packaged_resource") }', $utf8)
[IO.File]::WriteAllText((Join-Path $moduleDirectory 'qmldir'), "module Demo.Widgets`nBadge 1.0 Badge.qml`n", $utf8)
function Write-Badge([string] $marker) {
    [IO.File]::WriteAllText($badge, ('import QtQuick 2.5; Rectangle {{ width: 120; height: 100; Component.onCompleted: console.log("{0}") }}' -f $marker), $utf8)
}
Write-Badge 'packaged_module_initial'

function Write-Preview([string] $marker) {
    $source = @"
import QtQuick 2.5
import Demo.Widgets 1.0
Rectangle {
    width: 120; height: 100
    Badge { anchors.fill: parent }
    Component.onCompleted: {
        console.log("$marker")
        var probe = Qt.createComponent("qrc:/smoke/Probe.qml")
        if (probe.status === Component.Ready)
            probe.createObject(this)
    }
}
"@
    [IO.File]::WriteAllText($main, $source, $utf8)
}

# The packaged preview must use its own Qt and rcc rather than the SDK
# present on this build runner.
$env:PATH = "$bin;$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"
foreach ($variable in @('QT_PLUGIN_PATH', 'QML2_IMPORT_PATH', 'QML_IMPORT_PATH', 'QTDIR', 'QT_ROOT_DIR', 'QT_HOST_PATH')) {
    Remove-Item "Env:$variable" -ErrorAction SilentlyContinue
}
$env:QT_QPA_PLATFORM = if (Test-Path -LiteralPath (Join-Path $bin 'platforms\qoffscreen.dll')) { 'offscreen' } else { 'windows' }
$env:QT_QUICK_BACKEND = 'software'
$env:QT_FORCE_STDERR_LOGGING = '1'
$actualBuildInfo = (& $exe.FullName --version) -join "`n"
if ($LASTEXITCODE -ne 0 -or $actualBuildInfo -ne $expectedBuildInfo) {
    throw "Packaged executable build metadata mismatch: $actualBuildInfo"
}

function Wait-Preview([string] $marker) {
    for ($i = 0; $i -lt 120; $i++) {
        $process.Refresh()
        if ($process.HasExited) { throw "Preview exited early ($($process.ExitCode)) before $marker" }
        $output = (Get-Content -LiteralPath $stdout, $stderr -Raw -ErrorAction SilentlyContinue) -join "`n"
        if ($output.Contains($marker)) { return }
        Start-Sleep -Milliseconds 250
    }
    throw "Timed out waiting for $marker"
}

Write-Preview 'packaged_initial'
$process = Start-Process -FilePath $exe.FullName -ArgumentList ('"ui/{0}" .' -f (Split-Path -Leaf $main)) `
    -WorkingDirectory $project -WindowStyle Hidden -RedirectStandardOutput $stdout `
    -RedirectStandardError $stderr -PassThru
try {
    Wait-Preview 'packaged_initial'
    Wait-Preview 'packaged_resource'
    Wait-Preview 'packaged_module_initial'
    Write-Badge 'packaged_module_changed'
    Wait-Preview 'packaged_module_changed'
    Write-Preview 'packaged_reloaded'
    Wait-Preview 'packaged_reloaded'
    Write-Host 'Packaged executable loaded QML URI modules, compiled its QRC and reloaded module and entry file edits.'
} finally {
    $process.Refresh()
    if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
    $process.WaitForExit()
    Get-Content -LiteralPath $stdout, $stderr -ErrorAction SilentlyContinue
}
