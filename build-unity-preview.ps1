param([switch]$SkipBuild, [string]$UnityEditor, [string]$NativeOut = "build_unity")
$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot
if (!$SkipBuild) {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $repoRoot "build.ps1") -Out $NativeOut
    if ($LASTEXITCODE -ne 0) { throw "Native build failed" }
}
$exportDir = Join-Path $repoRoot "unity\Assets\StreamingAssets\maps"
$export = Start-Process -FilePath (Join-Path $repoRoot "$NativeOut\Breach.exe") -ArgumentList @('--exportgeo', ('"' + $exportDir + '"')) -WindowStyle Hidden -Wait -PassThru
if ($export.ExitCode -ne 0) { throw "Native map export failed with exit code $($export.ExitCode)" }
$pluginDir = Join-Path $repoRoot "unity\Assets\Plugins\x86_64"
New-Item -ItemType Directory -Force -Path $pluginDir | Out-Null
Copy-Item -LiteralPath (Join-Path $repoRoot "$NativeOut\mw4_engine.dll") -Destination $pluginDir -Force
Write-Host "Native walkthrough plugin ready. Open an imported map scene and press Play."

if ($UnityEditor) {
    $unityProject = Join-Path $repoRoot "unity"
    $importLog = Join-Path $unityProject "preview-import.log"
    $editorArgs = @('-batchmode', '-quit', '-projectPath', ('"' + $unityProject + '"'), '-executeMethod', 'Breach.EditorTools.MigrationChecks.ImportAndValidate', '-logFile', ('"' + $importLog + '"'))
    $editor = Start-Process -FilePath $UnityEditor -ArgumentList $editorArgs -WindowStyle Hidden -Wait -PassThru
    if ($editor.ExitCode -ne 0) { throw "Unity import/checks failed. See $importLog" }
}
