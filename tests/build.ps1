[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$WindhawkRoot,

    [switch]$Smoke,

    [switch]$TaskView
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$mod = Join-Path $project 'prism-switcher.wh.cpp'
$compiler = Join-Path $WindhawkRoot 'Compiler\bin\clang++.exe'
$engine = Join-Path $WindhawkRoot 'Engine\1.7.3\64\windhawk.lib'
foreach ($path in @($compiler, $engine)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Windhawk 1.7.3 development file not found at $path"
    }
}

$source = Get-Content -LiteralPath $mod -Raw -Encoding UTF8
$version = [regex]::Match($source, '(?m)^// @version\s+(\S+)').Groups[1].Value
$libraries = [regex]::Match($source, '(?m)^// @compilerOptions[ \t]+([^\r\n]+)').Groups[1].Value -split '\s+'
if (-not $version -or -not $libraries[0]) {
    throw 'Could not read the Windhawk build metadata.'
}

$output = Join-Path ([System.IO.Path]::GetTempPath()) "PrismSwitcher-$PID"
New-Item -ItemType Directory -Path $output -Force | Out-Null
$common = @(
    '--target=x86_64-w64-mingw32'
    '-std=c++23'
    '-O2'
    '-DUNICODE'
    '-D_UNICODE'
    '-DWINVER=0x0A00'
    '-D_WIN32_WINNT=0x0A00'
    '-D_WIN32_IE=0x0A00'
    '-DNTDDI_VERSION=0x0A000008'
    '-D__USE_MINGW_ANSI_STDIO=0'
    '-DWH_MOD'
    '-include'
    'windhawk_api.h'
    '-Wall'
    '-Wextra'
    '-Werror'
)
$dll = Join-Path $output 'prism-switcher.dll'
$idFlag = '-DWH_MOD_ID=L\"prism-switcher\"'
$versionFlag = '-DWH_MOD_VERSION=L\"' + $version + '\"'
if ($PSVersionTable.PSVersion.Major -ge 7 -and $PSNativeCommandArgumentPassing -ne 'Legacy') {
    $idFlag = $idFlag.Replace('\"', '"')
    $versionFlag = $versionFlag.Replace('\"', '"')
}
& $compiler @common -shared $idFlag $versionFlag $mod $engine @libraries -o $dll
if ($LASTEXITCODE) {
    throw "Mod compilation failed with exit code $LASTEXITCODE."
}
Write-Host "Built $dll"

if ($Smoke -or $TaskView) {
    $fixture = Join-Path $PSScriptRoot 'smoke.cpp'
    $exe = Join-Path $output 'prism-smoke.exe'
    & $compiler @common -static -DWH_EDITING -Wno-unused-parameter $fixture @libraries -lpsapi -o $exe
    if ($LASTEXITCODE) {
        throw "Smoke compilation failed with exit code $LASTEXITCODE."
    }
    if ($TaskView) {
        & $exe --task-view
    } else {
        & $exe
    }
    if ($LASTEXITCODE) {
        throw "Smoke tests failed with exit code $LASTEXITCODE."
    }
}
