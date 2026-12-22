param([Parameter(Mandatory=$true)][string]$BuildDir, [string]$WixDir)
$ErrorActionPreference='Stop'
$BuildDir=[IO.Path]::GetFullPath($BuildDir)
$package=Join-Path $BuildDir 'portable'
if (!(Test-Path "$package\MoschataTunnel.exe") -or !(Test-Path "$package\MoschataVPN.exe")) {throw 'Build package first'}
if (!$WixDir) {
    $archive=Join-Path $BuildDir 'wix314.zip'
    $WixDir=Join-Path $BuildDir 'wix314'
    Invoke-WebRequest 'https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip' -OutFile $archive
    if ((Get-FileHash $archive).Hash -ne '6AC824E1642D6F7277D0ED7EA09411A508F6116BA6FAE0AA5F2C7DAA2FF43D31') {throw 'Unexpected WiX binaries'}
    Expand-Archive $archive -DestinationPath $WixDir -Force
}
$version=[regex]::Match((Get-Content "$PSScriptRoot\main.cpp" -Raw),'setApplicationVersion\("([0-9.]+)"\)').Groups[1].Value
if (!$version) {throw 'Version not found'}
Copy-Item "$PSScriptRoot\..\..\..\THIRD_PARTY_LICENSES.md" $package -Force
$xml=[xml](Get-Content "$PSScriptRoot\installer.wxs" -Raw -Encoding utf8)
$xml.Wix.Product.Version=$version
$folder=$xml.Wix.Product.Directory.Directory | Where-Object Id -eq ProgramFiles64Folder
$script:counter=0
function Add-MsiNode($parent,[string]$name,[hashtable]$attrs) {
    $node=$xml.CreateElement($name,$xml.DocumentElement.NamespaceURI)
    foreach($key in $attrs.Keys){$node.SetAttribute($key,$attrs[$key])}
    [void]$parent.AppendChild($node)
    return $node
}
function Add-MsiPayload($parent,$directory) {
    foreach ($item in (Get-ChildItem -LiteralPath $directory -Force|Sort-Object Name)) {
        $script:counter++
        $i=$script:counter
        if($item.PSIsContainer){
            $child=Add-MsiNode $parent Directory @{Id="D$i";Name=$item.Name}
            Add-MsiPayload $child $item.FullName
        } elseif($item.Name -notin 'MoschataVPN.exe','MoschataTunnel.exe') {
            $component=Add-MsiNode $parent Component @{Id="C$i";Guid='*';Win64='yes'}
            [void](Add-MsiNode $component File @{Id="F$i";KeyPath='yes';Source=$item.FullName})
            [void](Add-MsiNode $xml.Wix.Product.Feature ComponentRef @{Id="C$i"})
        }
    }
}
Add-MsiPayload $folder.Directory $package
$xml.Save("$BuildDir\installer.wxs")
Push-Location $BuildDir
try {
    & "$WixDir\candle.exe" -nologo -arch x64 "-dPackage=$package" "-dIcon=$PSScriptRoot\moschata.ico" installer.wxs
    if($LASTEXITCODE){throw 'Installer compile failed'}
    & "$WixDir\light.exe" -nologo -sval -out MoschataVPN-Windows-x64.msi installer.wixobj
    if($LASTEXITCODE){throw 'Installer link failed'}
    $file='MoschataVPN-Windows-x64.msi'
    "$((Get-FileHash $file).Hash.ToLowerInvariant())  $file"|Set-Content SHA256SUMS.txt -Encoding ascii
}finally {Pop-Location}
