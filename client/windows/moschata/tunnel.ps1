param([Parameter(Mandatory=$true)][string]$Destination)
$ErrorActionPreference = 'Stop'
$Destination = [IO.Path]::GetFullPath($Destination).TrimEnd('\','/')
New-Item -ItemType Directory -Force $Destination | Out-Null
$stage = Join-Path $Destination ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $stage | Out-Null
Push-Location $stage
try {
    Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'engine') -File | Copy-Item -Destination $stage
    & (Join-Path $PSScriptRoot 'stage-relay.ps1') -Destination $stage
    go test -mod=readonly -count=1 -timeout 45s .
    if ($LASTEXITCODE) {throw 'Tunnel tests failed'}
    go build -mod=readonly -trimpath -ldflags '-s -w -H windowsgui' -o (Join-Path $Destination 'MoschataTunnel.exe') .
    if ($LASTEXITCODE) {throw 'Tunnel build failed'}

    $dll = Join-Path $Destination 'wintun.dll'
    if (!(Test-Path -LiteralPath $dll)) {
        Invoke-WebRequest -UseBasicParsing -Uri 'https://raw.githubusercontent.com/luminescq/PWDTT/42f089b0278439ca62cef6d09840772887a02ecd/assets/wintun.dll' -OutFile $dll
    }
    $hash = ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($dll))).Replace("-",""))
    if ($hash -ne 'E5DA8447DC2C320EDC0FC52FA01885C103DE8C118481F683643CACC3220DAFCE') {throw 'Unexpected Wintun binary'}
} finally {
    Pop-Location
    if ([IO.Path]::GetDirectoryName($stage) -eq $Destination -and [IO.Path]::GetFileName($stage) -match '^[a-f0-9-]{36}$') {
        Get-ChildItem -LiteralPath $stage -File | Remove-Item -Force
        [IO.Directory]::Delete($stage)
    }
}
