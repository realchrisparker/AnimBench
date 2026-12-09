# AnimBench: runs every test script in a fresh editor and prints the summary. Internal, not shipped.
#
#   powershell -ExecutionPolicy Bypass -File Docs\Tests\run_all.ps1            # all scripts
#   powershell -ExecutionPolicy Bypass -File Docs\Tests\run_all.ps1 34 40      # only test_34_* and test_40_*
#
# Close the editor first (it must not have the project open). Starts the editor with run_all.py, waits for it to quit, prints
# <Project>/Saved/AnimBenchTests/summary.txt, removes the test folder (Content/_AnimBenchTest) and exits with 0 when everything passed.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

[CmdletBinding(PositionalBinding = $false)]
param(
    [string]$Editor = "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe",
    [string]$Project = "",
    [int]$TimeoutMinutes = 60,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Only = @()
)

$tests = $PSScriptRoot
if (-not $Project) {
    # The plugin sits in <Project>/Plugins/AnimBench; the tests in its Docs/Tests.
    $projectDir = (Resolve-Path (Join-Path $tests "..\..\..\..")).Path
    $Project = (Get-ChildItem $projectDir -Filter *.uproject | Select-Object -First 1).FullName
}
if (-not $Project -or -not (Test-Path $Project)) { Write-Error "No .uproject found; pass -Project."; exit 2 }
if (-not (Test-Path $Editor)) { Write-Error "Editor not found: $Editor; pass -Editor."; exit 2 }
$projectDir = Split-Path $Project
$summary = Join-Path $projectDir "Saved\AnimBenchTests\summary.txt"
if (Test-Path $summary) { Remove-Item $summary }

$script = (Join-Path $tests "run_all.py").Replace("\", "/")
# Epic's Toolset Registry is turned on for test_32 (the agent toolsets); it is off by default in projects.
$arguments = "`"$Project`" -ExecCmds=`"py $script --quit $($Only -join ' ')`" -EnablePlugins=ToolsetRegistry -nosplash"
Write-Host "Starting the editor: $Project"
$process = Start-Process $Editor -ArgumentList $arguments -PassThru
if (-not $process.WaitForExit($TimeoutMinutes * 60 * 1000)) {
    Write-Warning "The tests did not finish within $TimeoutMinutes minutes; stopping the editor."
    $process.Kill()
}
Start-Sleep 2

# Saved test assets of a run the editor could not delete itself.
$leftover = Join-Path $projectDir "Content\_AnimBenchTest"
if (Test-Path $leftover) { Remove-Item $leftover -Recurse -Force }

if (-not (Test-Path $summary)) { Write-Error "No summary was written; see $projectDir\Saved\Logs."; exit 1 }
Get-Content $summary
if ((Get-Content $summary -Raw) -match "RESULT: PASS") { exit 0 } else { exit 1 }
