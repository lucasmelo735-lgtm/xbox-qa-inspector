# UPStation Xbox QA Inspector - Windows, Visual Studio 2022 + UWP C++ tools.
# Produces a signed test APPX. No certificate trust changes on the Windows host.
[CmdletBinding()]
param([string]$SdkVersion = '', [switch]$Clean)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
function Run-Checked([string]$Program, [string[]]$ArgsList) {
    & $Program @ArgsList
    if ($LASTEXITCODE -ne 0) { throw "$Program failed: exit $LASTEXITCODE" }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path $vswhere)) { throw 'Install Visual Studio 2022 with UWP C++ tools first.' }
$msbuild = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\MSBuild.exe' | Select-Object -First 1
if (!$msbuild) { throw 'MSBuild not found. Install Visual Studio 2022.' }
$kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
if (!$SdkVersion) {
    $SdkVersion = Get-ChildItem (Join-Path $kits 'bin') -Directory | Where-Object {
        $_.Name -match '^10\.0\.\d+\.0$' -and [version]$_.Name -ge [version]'10.0.22621.0' -and (Test-Path (Join-Path $_.FullName 'x64\fxc.exe')) -and (Test-Path (Join-Path $_.FullName 'x64\signtool.exe')) -and (Test-Path (Join-Path $kits ('UnionMetadata\'+$_.Name+'\Windows.winmd')))
    } | Sort-Object { [version]$_.Name } -Descending | Select-Object -ExpandProperty Name -First 1
}
if (!$SdkVersion) { throw 'Install Windows SDK 10.0.22621.0 or newer with UWP metadata and FXC.' }
$sign = Join-Path $kits ('bin\'+$SdkVersion+'\x64\signtool.exe')
if (!(Test-Path $sign)) { throw "SignTool not found: $sign" }
if ($Clean) { foreach ($p in @('bin','obj','AppPackages','dist')) { if(Test-Path $p){Remove-Item $p -Recurse -Force} } }
# Avoid collecting a stale .appx after a successful build.
if (Test-Path AppPackages) { Remove-Item AppPackages -Recurse -Force }
if (Test-Path dist) { Remove-Item dist -Recurse -Force }
Run-Checked $msbuild @('XboxQA.vcxproj','/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64',"/p:WindowsTargetPlatformVersion=$SdkVersion",'/p:AppxPackageSigningEnabled=false','/p:AppxBundle=Never','/p:GenerateAppxPackageOnBuild=true','/p:UapAppxPackageBuildMode=SideloadOnly','/v:minimal')
$package = Get-ChildItem AppPackages -Recurse -Filter '*.appx' | Where-Object { $_.Name -match '^XboxQA_' -and $_.FullName -notmatch '[\\/]Dependencies[\\/]' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (!$package) { $package = Get-ChildItem AppPackages -Recurse -Filter '*.appx' | Where-Object { $_.FullName -notmatch '[\\/]Dependencies[\\/]' } | Select-Object -First 1 }
if (!$package) { throw 'MSBuild did not produce an APPX. Inspect the build output.' }
New-Item -ItemType Directory -Force -Path dist | Out-Null
$target = Join-Path (Resolve-Path dist).Path 'Xbox_QA_Inspector_0.1_x64.appx'
Copy-Item $package.FullName $target
# Use a per-build temporary code signing certificate, not a bundled private key.
$cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=UPStation QA Test' -CertStoreLocation 'Cert:\CurrentUser\My' -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -NotAfter (Get-Date).AddYears(3)
try {
    Run-Checked $sign @('sign','/fd','SHA256','/sha1',$cert.Thumbprint,'/s','My',$target)
    Export-Certificate -Cert $cert -FilePath (Join-Path (Resolve-Path dist).Path 'UPStation_QA_Test.cer') | Out-Null
} finally { Remove-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -ErrorAction SilentlyContinue }
# Collect only x64 / neutral dependency packages that MSBuild selected.
$deps = Join-Path (Resolve-Path dist).Path 'Dependencies'
New-Item -ItemType Directory -Force -Path $deps | Out-Null
Get-ChildItem $package.Directory.FullName -Recurse -File | Where-Object { $_.FullName -match '[\\/]Dependencies[\\/]' -and $_.Extension -in @('.appx','.msix') -and $_.Name -notmatch '(?i)(arm64|_arm_|_x86_)' -and $_.FullName -notmatch '[\\/](x86|arm|arm64)[\\/]' } | ForEach-Object { Copy-Item $_.FullName (Join-Path $deps $_.Name) -Force }
Get-FileHash $target -Algorithm SHA256 | Format-List | Out-String | Set-Content (Join-Path dist 'SHA256.txt')
Copy-Item README.md dist
Write-Host "`nBuild concluido: $target" -ForegroundColor Green
Write-Host 'Instale pelo Device Portal do Xbox, junto com Dependencies se solicitadas. Certificado .cer apenas para uso de teste, se necessario.'
