param([Parameter(Mandatory=$true)][string]$BuildDir)
$ErrorActionPreference = 'Stop'
$BuildDir = [IO.Path]::GetFullPath($BuildDir)
$package = Join-Path $BuildDir 'portable'
if (Test-Path -LiteralPath $package) {throw 'Use a new build folder for a clean package'}
$qt = qmake -query QT_INSTALL_PREFIX
if ($LASTEXITCODE) {throw 'Qt is missing'}
& (Join-Path $PSScriptRoot 'tunnel.ps1') -Destination $BuildDir
cmake -S $PSScriptRoot -B $BuildDir -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DMOSCHATA_TESTS=ON
if ($LASTEXITCODE) {throw 'Configure failed'}
cmake --build $BuildDir --parallel 4
if ($LASTEXITCODE) {throw 'Build failed'}
ctest --test-dir $BuildDir --output-on-failure
if ($LASTEXITCODE) {throw 'Tests failed'}
New-Item -ItemType Directory -Path $package | Out-Null
foreach ($file in 'MoschataVPN.exe','MoschataTunnel.exe','wintun.dll') {
    Copy-Item -LiteralPath (Join-Path $BuildDir $file) -Destination $package
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '..\..\..\LICENSE') -Destination $package
windeployqt --release --no-translations --compiler-runtime --qmldir $PSScriptRoot --include-plugins qschannelbackend,qsvg --dir $package (Join-Path $package 'MoschataVPN.exe')
if ($LASTEXITCODE) {throw 'Qt deployment failed'}
