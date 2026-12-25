param([switch]$FixOnly,[switch]$Tests)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $targets = @('Fix')
    if (!$FixOnly) { $targets += 'Observer','Probe' }
    if ($Tests) { $targets += 'test_fix','inspect' }
    foreach ($target in $targets) {
        g++ -std=c++17 -O2 -Wall -static -o "$target.exe" "$target.cpp" -ldwmapi -luser32
        if ($LASTEXITCODE) {throw "$target build failed"}
    }
    g++ -std=c++17 -O2 -Wall -static -mwindows -o MoreScreenPlayfix.exe Fix.cpp -ldwmapi -luser32
    if ($LASTEXITCODE) {throw "Background build failed"}
    Copy-Item -LiteralPath .\Fix.exe -Destination .\FixProtect.exe -Force
} finally { Pop-Location }
