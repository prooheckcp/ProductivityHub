# Builds the shipping Windows app and its NSIS installer.
#
#   pwsh native/packaging/windows/package.ps1 [-BuildDir <dir>] [-Tests] [-SkipBuild] [-Generator <name>]
#
#   -BuildDir   default native/build/packaging
#   -Tests      also build the test executables (CI runs ctest on the same tree)
#   -SkipBuild  package an existing build
#   -Generator  CMake generator (default: CMake's choice, i.e. Visual Studio;
#               CI passes Ninja from a VS developer shell so ccache works)
#
# Output: native/dist/Shiba Track-<version>-x64-setup.exe
# Needs: CMake, MSVC, NSIS 3 (makensis on PATH or in Program Files).
param(
  [string]$BuildDir = "",
  [switch]$Tests,
  [switch]$SkipBuild,
  [string]$Generator = ""
)
$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$here = $PSScriptRoot
$native = (Resolve-Path (Join-Path $here "..\..")).Path
$repo = (Resolve-Path (Join-Path $native "..")).Path
if (-not $BuildDir) { $BuildDir = Join-Path $native "build\packaging" }
$appName = "Shiba Track"
$exeName = "$appName.exe"

function Step($msg) { Write-Host "`n==> $msg" }
function Invoke-Checked {
  param([string]$File, [string[]]$Arguments)
  & $File @Arguments
  if ($LASTEXITCODE -ne 0) { throw "$File failed with exit code $LASTEXITCODE" }
}

if (-not $SkipBuild) {
  Step "Configure ($BuildDir)"
  $env:CCACHE_BASEDIR = $repo
  $cfg = @("-S", $native, "-B", $BuildDir,
           "-DCMAKE_BUILD_TYPE=Release",
           "-DSHIBA_RELEASE_IDENTITY=ON",
           "-DSHIBA_BUILD_TESTS=$(if ($Tests) { 'ON' } else { 'OFF' })")
  if ($Generator) { $cfg += @("-G", $Generator) }
  Invoke-Checked cmake $cfg

  Step "Build"
  $jobs = if ($env:JOBS) { $env:JOBS } else { "3" }
  $build = @("--build", $BuildDir, "--config", "Release", "-j", $jobs)
  if (-not $Tests) { $build += @("--target", "ShibaTrack") }
  Invoke-Checked cmake $build
}

$cache = Get-Content (Join-Path $BuildDir "CMakeCache.txt")
$version = ($cache | Select-String -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(.+)$').Matches[0].Groups[1].Value
if (-not $version) { throw "could not read the project version" }

# Multi-config generators (Visual Studio) put the exe under Release\.
$outDir = Join-Path $BuildDir "app\Release"
if (-not (Test-Path (Join-Path $outDir $exeName))) { $outDir = Join-Path $BuildDir "app" }
foreach ($f in @($exeName, "pdfium.dll", "assets\locales")) {
  if (-not (Test-Path (Join-Path $outDir $f))) { throw "missing $f in $outDir" }
}

Step "Stage"
$stage = Join-Path $BuildDir "stage"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item (Join-Path $outDir $exeName) $stage
Copy-Item (Join-Path $outDir "pdfium.dll") $stage
Copy-Item -Recurse (Join-Path $outDir "assets") (Join-Path $stage "assets")

# The exe must not need the VC++ redistributable (static CRT, see native/CMakeLists.txt).
$dumpbin = Get-Command dumpbin -ErrorAction SilentlyContinue
if ($dumpbin) {
  $deps = & dumpbin /nologo /dependents (Join-Path $stage $exeName) | Out-String
  Write-Host $deps
  if ($deps -match '(?i)(vcruntime|msvcp)\d+\.dll') { throw "exe depends on the VC++ runtime DLLs" }
}

Step "NSIS"
$makensis = Get-Command makensis -ErrorAction SilentlyContinue
$makensisPath = if ($makensis) { $makensis.Source } else {
  @("${env:ProgramFiles(x86)}\NSIS\makensis.exe", "$env:ProgramFiles\NSIS\makensis.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $makensisPath) { throw "makensis not found (install NSIS 3)" }

$dist = Join-Path $native "dist"
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$out = Join-Path $dist "$appName-$version-x64-setup.exe"
Invoke-Checked $makensisPath @("/V3", "/DVERSION=$version", "/DSRC_DIR=$stage", "/DOUT_FILE=$out",
                               (Join-Path $here "installer.nsi"))

Step "Done"
$size = "{0:N1} MB" -f ((Get-Item $out).Length / 1MB)
Write-Host "installer: $out ($size)"
