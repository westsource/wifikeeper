$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$native = Join-Path $root 'native'
$dist = Join-Path $root 'dist'
$out = Join-Path $dist 'WifiKeeper.exe'

$zig = $env:ZIG
if ([string]::IsNullOrWhiteSpace($zig) -or !(Test-Path $zig)) {
    $zig = $null
    $candidates = @(
        (Join-Path $root 'tools\zig\zig.exe'),
        'D:\tmp\zig\zig-x86_64-windows-0.14.1\zig.exe',
        'D:\tools\zig\zig.exe'
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            $zig = $candidate
            break
        }
    }
}
if ([string]::IsNullOrWhiteSpace($zig)) {
    $command = Get-Command zig.exe -ErrorAction SilentlyContinue
    if ($command) {
        $zig = $command.Source
    }
}
if ([string]::IsNullOrWhiteSpace($zig) -or !(Test-Path $zig)) {
    throw 'Zig 0.14.1 not found. Set $env:ZIG to zig.exe or add it to PATH.'
}

New-Item -ItemType Directory -Force -Path $dist | Out-Null

$rcSource = Join-Path $native 'resources.rc'
$rcOutput = Join-Path ([System.IO.Path]::GetTempPath()) ("WifiKeeper-{0}.res" -f $PID)
& $zig rc $rcSource $rcOutput
if ($LASTEXITCODE -ne 0) {
    throw ("Resource compilation failed with exit code " + $LASTEXITCODE)
}

$sources = @(
    (Join-Path $native 'main.c'),
    (Join-Path $native 'config.c'),
    (Join-Path $native 'strings.c'),
    (Join-Path $native 'wlan.c'),
    (Join-Path $native 'netcheck.c')
)

$arguments = @(
    'cc',
    '-target', 'x86_64-windows-gnu',
    '-Os',
    '-s',
    '-municode',
    '-Wl,--subsystem,windows',
    '-I', $native,
    '-o', $out
) + $sources + @(
    $rcOutput,
    '-luser32',
    '-lshell32',
    '-ladvapi32',
    '-lcrypt32',
    '-lwlanapi',
    '-lwinhttp',
    '-lcomctl32',
    '-lgdi32',
    '-limm32'
)

& $zig @arguments
$buildExit = $LASTEXITCODE
Remove-Item $rcOutput -Force -ErrorAction SilentlyContinue
if ($buildExit -ne 0) {
    throw ("Compilation failed with exit code " + $buildExit)
}

Copy-Item (Join-Path $native 'WifiKeeper.exe.manifest') (Join-Path $dist 'WifiKeeper.exe.manifest') -Force

$item = Get-Item $out
Write-Host ("Built {0} ({1:N0} bytes)" -f $item.FullName, $item.Length)
