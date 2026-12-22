param([Parameter(Mandatory=$true)][string]$Directory,[Parameter(Mandatory=$true)][string]$Version)
$ErrorActionPreference='Stop'
if ($Version -notmatch '^[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,4}$') {throw 'Invalid version'}
$revision=git -C $Directory rev-parse HEAD
if ($LASTEXITCODE -or $revision -notmatch '^[0-9a-f]{40}$') {throw 'Commit the installer before signing'}
$name='MoschataVPN-Windows-x64.msi'
git -C $Directory diff --quiet HEAD -- $name
if ($LASTEXITCODE) {throw 'Installer differs from the commit'}
$file=Get-Item (Join-Path $Directory $name)
$hash=(Get-FileHash $file.FullName).Hash.ToLowerInvariant()
$size=$file.Length
$payload=[Text.Encoding]::UTF8.GetBytes("$Version`n$size`n$hash`n$revision")
$key=[Security.Cryptography.CngKey]::Open("MoschataVPN.Windows.Updates.v1")
$signer=[Security.Cryptography.ECDsaCng]::new($key)
try {
    $signature=$signer.SignData($payload,[Security.Cryptography.HashAlgorithmName]::SHA256)
    if (!$signer.VerifyData($payload,$signature,[Security.Cryptography.HashAlgorithmName]::SHA256)) {throw 'Could not verify signature'}
    $output=[ordered]@{version=$Version;size=$size;sha256=$hash;revision=$revision;signature=[Convert]::ToBase64String($signature)}
    [IO.File]::WriteAllText((Join-Path $Directory 'latest.json'),($output|ConvertTo-Json -Compress)+"`n")
} finally {
    $signer.Dispose()
    $key.Dispose()
}
