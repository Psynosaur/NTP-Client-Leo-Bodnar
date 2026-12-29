[CmdletBinding()]
param([switch]$DebugBuild)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$buildDir = Join-Path $root 'build'
$distDir = Join-Path $root 'dist'
$src = Join-Path $root 'src'
$res = Join-Path $root 'res'
New-Item -ItemType Directory -Force -Path $buildDir, $distDir | Out-Null

$gxxCommand = Get-Command g++ -ErrorAction SilentlyContinue
$gxx = if ($gxxCommand) { $gxxCommand.Source } else { $null }
if (-not $gxx) {
    foreach ($candidate in @('C:\msys64\ucrt64\bin\g++.exe', 'C:\msys64\mingw64\bin\g++.exe')) {
        if (Test-Path $candidate) { $gxx = $candidate; break }
    }
}
if (-not $gxx) { throw 'MinGW-w64 g++ was not found. Install MSYS2 UCRT64 (gcc / mingw-w64-ucrt-x86_64-gcc) or put g++ on PATH.' }
$compilerDir = Split-Path -Parent $gxx
$windres = Join-Path $compilerDir 'windres.exe'
if (-not (Test-Path $windres)) { throw "windres.exe not found next to $gxx" }

$common = @(
    '-std=c++17', '-Wall', '-Wextra', '-Wshadow', '-DUNICODE', '-D_UNICODE',
    '-fno-exceptions', '-fno-rtti', '-ffunction-sections', '-fdata-sections'
)
if ($DebugBuild) { $optimize = @('-O0', '-g') } else { $optimize = @('-O2', '-DNDEBUG') }
$link = @('-static', '-static-libgcc', '-static-libstdc++', '-Wl,--gc-sections')
if (-not $DebugBuild) { $link += '-Wl,-s' }
$leoDefine = '-DNTP_LEO_EXPERIMENTAL=1'
$guiLibs = @('-lws2_32', '-lcomctl32', '-lshell32', '-ladvapi32', '-lgdi32', '-luser32')
$leoLibs = @('-lhid', '-lsetupapi', '-lcfgmgr32')

$resourceObject = Join-Path $buildDir 'app.res.o'
$leoResourceObject = Join-Path $buildDir 'app-leo.res.o'
Push-Location $res
try {
    & $windres -i app.rc -o $resourceObject
    if ($LASTEXITCODE -ne 0) { throw 'windres failed (standard)' }
    & $windres -DNTP_LEO_EXPERIMENTAL=1 -i app.rc -o $leoResourceObject
    if ($LASTEXITCODE -ne 0) { throw 'windres failed (experimental)' }
} finally { Pop-Location }

Write-Host 'Building standard GUI (multi-reference NTP only)...'
& $gxx @common @optimize -mwindows -municode (Join-Path $src 'gui.cpp') (Join-Path $src 'ntp_core.cpp') (Join-Path $src 'ntp_consensus.cpp') $resourceObject -o (Join-Path $distDir 'NtpClient.exe') @link @guiLibs
if ($LASTEXITCODE -ne 0) { throw 'GUI build failed' }

Write-Host 'Building experimental Leo GUI...'
& $gxx @common @optimize $leoDefine -mwindows -municode (Join-Path $src 'gui.cpp') (Join-Path $src 'gpsdo.cpp') (Join-Path $src 'nmea.cpp') (Join-Path $src 'ntp_core.cpp') (Join-Path $src 'ntp_consensus.cpp') (Join-Path $src 'clock_steer.cpp') $leoResourceObject -o (Join-Path $distDir 'NtpClient-LeoExperimental.exe') @link @guiLibs @leoLibs
if ($LASTEXITCODE -ne 0) { throw 'Experimental GUI build failed' }

Write-Host 'Building standard CLI (NTP only)...'
& $gxx @common @optimize -municode (Join-Path $src 'cli.cpp') (Join-Path $src 'ntp_core.cpp') (Join-Path $src 'ntp_consensus.cpp') -o (Join-Path $distDir 'ntpclient-cli.exe') @link -lws2_32 -ladvapi32 -luser32
if ($LASTEXITCODE -ne 0) { throw 'CLI build failed' }

Write-Host 'Building experimental Leo CLI...'
& $gxx @common @optimize $leoDefine -municode (Join-Path $src 'cli.cpp') (Join-Path $src 'gpsdo.cpp') (Join-Path $src 'nmea.cpp') (Join-Path $src 'ntp_core.cpp') (Join-Path $src 'ntp_consensus.cpp') -o (Join-Path $distDir 'ntpclient-cli-LeoExperimental.exe') @link -lws2_32 -ladvapi32 @leoLibs -luser32
if ($LASTEXITCODE -ne 0) { throw 'Experimental CLI build failed' }

Write-Host 'Building and running offline tests...'
$testExe = Join-Path $buildDir 'core_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\core_tests.cpp') (Join-Path $src 'ntp_core.cpp') -o $testExe @link -lws2_32 -ladvapi32
if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
& $testExe
if ($LASTEXITCODE -ne 0) { throw 'Offline NTP tests failed' }

$consensusTestExe = Join-Path $buildDir 'ntp_consensus_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\ntp_consensus_tests.cpp') (Join-Path $src 'ntp_consensus.cpp') -o $consensusTestExe @link
if ($LASTEXITCODE -ne 0) { throw 'Consensus test build failed' }
& $consensusTestExe
if ($LASTEXITCODE -ne 0) { throw 'Offline consensus tests failed' }

$steerTestExe = Join-Path $buildDir 'clock_steer_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\clock_steer_tests.cpp') (Join-Path $src 'clock_steer.cpp') -o $steerTestExe
if ($LASTEXITCODE -ne 0) { throw 'Rate steering test build failed' }
& $steerTestExe
if ($LASTEXITCODE -ne 0) { throw 'Offline rate steering tests failed' }

$chartTestExe = Join-Path $buildDir 'chart_window_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\chart_window_tests.cpp') -o $chartTestExe
if ($LASTEXITCODE -ne 0) { throw 'Chart window test build failed' }
& $chartTestExe
if ($LASTEXITCODE -ne 0) { throw 'Offline chart window tests failed' }

$gpsdoTestExe = Join-Path $buildDir 'gpsdo_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\gpsdo_tests.cpp') (Join-Path $src 'gpsdo.cpp') (Join-Path $src 'ntp_core.cpp') -o $gpsdoTestExe @link -lws2_32 -ladvapi32 @leoLibs
if ($LASTEXITCODE -ne 0) { throw 'GPSDO test build failed' }
& $gpsdoTestExe
if ($LASTEXITCODE -ne 0) { throw 'Offline GPSDO tests failed' }

$nmeaTestExe = Join-Path $buildDir 'nmea_tests.exe'
& $gxx @common @optimize (Join-Path $root 'tests\nmea_tests.cpp') (Join-Path $src 'nmea.cpp') (Join-Path $src 'ntp_core.cpp') -o $nmeaTestExe @link -lws2_32 -ladvapi32 -lsetupapi -lcfgmgr32 -luser32
if ($LASTEXITCODE -ne 0) { throw 'NMEA test build failed' }
& $nmeaTestExe
if ($LASTEXITCODE -ne 0) { throw 'Offline NMEA tests failed' }

Copy-Item -LiteralPath (Join-Path $root 'README.md') -Destination $distDir -Force
Copy-Item -LiteralPath (Join-Path $root 'LICENSE.txt') -Destination $distDir -Force
Get-Item (Join-Path $distDir 'NtpClient.exe'), (Join-Path $distDir 'NtpClient-LeoExperimental.exe'),
    (Join-Path $distDir 'ntpclient-cli.exe'), (Join-Path $distDir 'ntpclient-cli-LeoExperimental.exe') |
    Select-Object Name, Length, LastWriteTime
