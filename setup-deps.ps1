$ErrorActionPreference = 'Stop'

$Organization = "moonlight-stream"
$PrebuiltRepo = "moonlight-qt-deps"
$TargetDir = Join-Path $PSScriptRoot "libs\windows"
$Assets = @("windows-x64.zip", "windows-ARM64.zip")
$Tag = "v22"

if (Test-Path $TargetDir) {
    Write-Host "Cleaning target directory..." -ForegroundColor Cyan
    Remove-Item -Path "$TargetDir\*" -Recurse -Force
} else {
    New-Item -ItemType Directory -Path $TargetDir | Out-Null
}

foreach ($AssetName in $Assets) {
    $Url = "https://github.com/$Organization/$PrebuiltRepo/releases/download/$Tag/$AssetName"
    $ArchivePath = Join-Path $env:TEMP $AssetName

    Write-Host "Downloading $AssetName..." -ForegroundColor Cyan
    curl.exe -s -L -f -o "$ArchivePath" "$Url"
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }

    Write-Host "Extracting $AssetName..." -ForegroundColor Cyan
    Expand-Archive -Path $ArchivePath -DestinationPath $TargetDir -Force
    Remove-Item $ArchivePath
}

# Local updates carry bounded zlib streams. Compile the pinned inflater into
# Moonbeam so the portable package has no additional DLL dependency.
$ZlibZip = Join-Path $env:TEMP "zlib132.zip"
curl.exe -s -L -f -o "$ZlibZip" "https://github.com/madler/zlib/releases/download/v1.3.2/zlib132.zip"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ((Get-FileHash $ZlibZip -Algorithm SHA256).Hash -ne "e8bf55f3017aa181690990cb58a994e77885da140609fc8f94abe9b65d2cae28") {
    throw "Unexpected zlib checksum"
}
Expand-Archive -Path $ZlibZip -DestinationPath $TargetDir -Force
Remove-Item $ZlibZip

Write-Host "Dependencies successfully deployed" -ForegroundColor Green