param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("asan", "leak")]
    [string]$Mode,

    [string[]]$Targets = @("redhat-test", "redhat", "rea2sp", "rea2st", "rea2cp", "rea2ct"),

    [ValidateSet("Debug", "RelWithDebInfo", "Release")]
    [string]$Config = "Debug",

    [switch]$Reconfigure
)

$ErrorActionPreference = "Stop"

$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$repoRoot = (Resolve-Path "$PSScriptRoot\..").Path
$srcDir = Join-Path $repoRoot "src"
$buildDir = Join-Path $repoRoot ("build-" + $Mode)
$sdlCache = Join-Path $repoRoot "build\_deps\sdl3-src"

if ($Reconfigure -or -not (Test-Path (Join-Path $buildDir "CMakeCache.txt"))) {
    $cfgArgs = @(
        "-S", $srcDir,
        "-B", $buildDir,
        "-G", "Visual Studio 17 2022",
        "-A", "Win32",
        "-T", "host=x86"
    )
    if ($Mode -eq "asan") {
        $cfgArgs += "-DA2_ASAN=ON"
        $cfgArgs += "-DA2_LEAK_TRACKER=OFF"
    } else {
        $cfgArgs += "-DA2_ASAN=OFF"
        $cfgArgs += "-DA2_LEAK_TRACKER=ON"
    }
    if (Test-Path $sdlCache) {
        $cfgArgs += "-DFETCHCONTENT_SOURCE_DIR_SDL3=$sdlCache"
    }
    Write-Host "Configuring $buildDir ($Mode)..."
    & $cmake @cfgArgs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$buildArgs = @(
    "--build", $buildDir,
    "--config", $Config,
    "--target"
) + $Targets

Write-Host "Building targets ($($Targets -join ', ')) in $buildDir [$Config]..."
& $cmake @buildArgs
exit $LASTEXITCODE
