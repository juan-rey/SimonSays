<#
.SYNOPSIS
    Checks that every MSBuild route makes the gaze helper that its app needs.

.DESCRIPTION
    Covers dwell.spec.md REQ-N10 (AC-47, AC-51) and the first half of AC-49.
    Each route starts without its helper and has to make it again:

      SimonSays.vcxproj, Release Win32 (AC-47)  Release\SSGazeHelper64.exe, x64
      SimonSays.vcxproj, Release x64 (AC-51)    x64\Release\SSGazeHelper32.exe, x86
      SimonSays.sln, Release Win32              Release\SSGazeHelper64.exe, x64
      SimonSays.sln, Release x64                x64\Release\SSGazeHelper32.exe, x86

    A route passes when the build succeeds, the helper is back with the right
    architecture, and the helper's project gives no warning. Last, the
    installer's pre-build check has to accept Release\ (AC-49). The two
    platforms build at the same time, so a route that builds the wrong one can
    make the other fail too.

    Not covered: builds inside Visual Studio, the installer itself (AC-48),
    and that the pre-build check refuses a missing or x86 helper (AC-49).

    Needs the Visual Studio that builds SimonSays, and no SimonSays running
    from this repository: the script names it and stops, for you to exit it.
    The installed SimonSays can stay open. The script closes no program, opens
    no window, and runs neither the app nor the helper.

    It leaves the Release builds up to date with the sources, as any build
    does, and puts back a helper that a build did not make. It takes seconds,
    or a minute or two when the app has to be compiled.

    Exit code: 0 all passed, 1 something failed, 2 the check could not run.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\checks\check_helper_builds.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

# From the file itself: 'x86', 'x64' or the raw PE machine type.
function Get-PeArchitecture([string]$Path) {
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $machine = [BitConverter]::ToUInt16($bytes, [BitConverter]::ToInt32($bytes, 0x3C) + 4)
    switch ($machine) {
        0x014C  { 'x86' }
        0x8664  { 'x64' }
        default { '0x{0:X4}' -f $machine }
    }
}

$script:passed = 0
$script:failed = 0
function Write-Result([string]$What, [string]$Problem, [string[]]$Details) {
    if (-not $Problem) {
        $script:passed++
        Write-Host "PASS  $What"
        return
    }
    $script:failed++
    Write-Host "FAIL  ${What}: $Problem"
    foreach ($line in $Details) { Write-Host "      $line" }
}

# A program running from the build folders keeps its file locked.
$running = @(Get-Process -Name SimonSays, SSGazeHelper64, SSGazeHelper32 -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith("$repoRoot\", [StringComparison]::OrdinalIgnoreCase) })
if ($running) {
    Write-Host 'Could not run: exit this SimonSays first (tray menu > Exit).'
    foreach ($process in $running) { Write-Host "  $($process.Path)" }
    exit 2
}

# The same MSBuild as the build gate (AGENTS.md section 5).
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = $null
if (Test-Path -LiteralPath $vswhere) {
    $msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
}
if (-not $msbuild) {
    Write-Host 'Could not run: MSBuild not found. Install the Visual Studio that builds SimonSays.'
    exit 2
}

# One build, in a process of its own. CL makes the compiler take three files at
# once; MSBuild does not track it, so it makes no later build start over.
# Quiet: only the warnings and the errors are printed.
$build = {
    param([string]$MSBuild, [string[]]$Arguments)
    $env:CL = '/MP3'
    $output = @(& $MSBuild $Arguments /nologo /v:quiet)
    @{ ExitCode = $LASTEXITCODE; Output = $output }
}

$platforms = @(
    @{ Name = 'Win32'; Helper = 'Release\SSGazeHelper64.exe'; Architecture = 'x64' }
    @{ Name = 'x64'; Helper = 'x64\Release\SSGazeHelper32.exe'; Architecture = 'x86' }
)

foreach ($file in 'SimonSays.vcxproj', 'SimonSays.sln') {
    Write-Host "Building $file, Release Win32 and x64..."
    foreach ($platform in $platforms) {
        $helper = Join-Path $repoRoot $platform.Helper
        if (Test-Path -LiteralPath $helper) { Move-Item -LiteralPath $helper -Destination "$helper.aside" -Force }
    }
    try {
        # Together, because the two platforms share no folder that they write to.
        foreach ($platform in $platforms) {
            $arguments = @((Join-Path $repoRoot $file), '/p:Configuration=Release', "/p:Platform=$($platform.Name)")
            # MSBuild cannot build the solution's installer project, so only the helper.
            if ($file -like '*.sln') { $arguments += '/t:SSGazeHelper' }
            $platform.Job = Start-Job -ScriptBlock $build -ArgumentList $msbuild, $arguments
        }
        foreach ($platform in $platforms) {
            $result = Receive-Job $platform.Job -Wait
            $helper = Join-Path $repoRoot $platform.Helper
            $problem = if ($result.ExitCode -ne 0) { "the build failed (exit $($result.ExitCode))" }
            elseif (-not (Test-Path -LiteralPath $helper)) { 'the build did not make it' }
            elseif ((Get-PeArchitecture $helper) -ne $platform.Architecture) { "it is $(Get-PeArchitecture $helper)" }
            elseif ($result.Output -like '*SSGazeHelper.vcxproj]') { "the helper's project gives warnings" }
            Write-Result "$file, Release $($platform.Name): $($platform.Helper), $($platform.Architecture)" $problem $result.Output
        }
    }
    finally {
        foreach ($platform in $platforms) {
            if ($platform.Job) { Remove-Job $platform.Job -Force; $platform.Job = $null }
            $helper = Join-Path $repoRoot $platform.Helper
            if (Test-Path -LiteralPath "$helper.aside") {
                if (Test-Path -LiteralPath $helper) { Remove-Item -LiteralPath "$helper.aside" }
                else { Move-Item -LiteralPath "$helper.aside" -Destination $helper }
            }
        }
    }
}

& (Join-Path $repoRoot 'SimonSaysInstaller\CheckInstallerInputs.ps1') -ReleaseDir (Join-Path $repoRoot 'Release')
$problem = if ($LASTEXITCODE -ne 0) { "it refuses the folder (exit $LASTEXITCODE)" }
Write-Result 'CheckInstallerInputs.ps1 accepts Release\' $problem

Write-Host "$($script:passed) of $($script:passed + $script:failed) passed."
if ($script:failed) { exit 1 }
exit 0
