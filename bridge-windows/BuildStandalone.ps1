# SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
# Package the already verified 1.5.0 service runtime, without the old GUI.
# WiX 5.0.2 with WixToolset.Firewall.wixext and WixToolset.Util.wixext.
# PRIVATE deployment only. The MSI embeds the machine and operator profile.
[CmdletBinding()]
param(
    [switch]$PrivateDeployment,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Profile,
    [Parameter(Mandatory)][string]$Output,
    [string]$Wix='wix.exe'
)
$ErrorActionPreference='Stop'
if(!$PrivateDeployment){throw 'The MSI embeds private settings. Use -PrivateDeployment only for local deployment.'}
$payload=(Resolve-Path -LiteralPath $Runtime).Path
$ini=(Resolve-Path -LiteralPath $Profile).Path
$fields=@{}
foreach($line in (Get-Content -LiteralPath $ini -Encoding utf8)){
    if ($line -match '^([a-zA-Z]+)=(.+)$'){$fields[$Matches[1]]=$Matches[2]}
}
if($fields.Role -notin @('client','server') -or $fields.Computer -notmatch '^[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,14}$' -or
   $fields.OperatorSid -notmatch '^S-1-5-21-(\d+-){3}\d+$'){throw 'Expected the protected 1.5.0 service profile'}
foreach($name in 'deskflow-daemon.exe','deskflow-server.exe','deskflow-client.exe','Qt6Core.dll','Qt6Network.dll','libssl-3-x64.dll','libcrypto-3-x64.dll','LICENSE','LICENSE_EXCEPTION','OpenSSL-LICENSE.txt'){
    if(!(Test-Path -LiteralPath (Join-Path $payload $name) -PathType Leaf)){throw "Missing $name"}
}
if(Test-Path -LiteralPath $Output){throw 'Use a new output file.'}
$machine=$fields.Computer.ToUpperInvariant()
& $Wix build -arch x64 -ext WixToolset.Util.wixext -ext WixToolset.Firewall.wixext -d "Machine=$machine" -d "Role=$($fields.Role)" -d "Profile=$ini" -d "Payload=$payload" -o $Output "$PSScriptRoot\Standalone.wxs"
if($LASTEXITCODE -ne 0){throw 'WiX build failed'}
Get-FileHash -LiteralPath $Output
