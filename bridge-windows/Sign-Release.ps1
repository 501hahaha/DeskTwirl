# SPDX-FileCopyrightText: 2027 DeskTwirl contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
# Publishing key is scoped to the publisher's Windows profile, never the LAN identity.
[CmdletBinding()]
param([string]$Package,[switch]$Initialize,[string]$Container='DeskTwirl.Release.v1')
$ErrorActionPreference='Stop'
$params=[Security.Cryptography.CspParameters]::new(24)
$params.KeyContainerName=$Container
$params.Flags=[Security.Cryptography.CspProviderFlags]::UseNonExportableKey
if(!$Initialize){$params.Flags=[Security.Cryptography.CspProviderFlags]::UseExistingKey}
$rsa=[Security.Cryptography.RSACryptoServiceProvider]::new(3072,$params)
try {
    if($Initialize){$rsa.ToXmlString($false);return}
    $key=$rsa.ToXmlString($false)
    $code=Get-Content -LiteralPath "$PSScriptRoot\..\src\apps\deskflow-gui\bridge\UpdatePackage.cs" -Encoding UTF8 -Raw
    if(!$code.Contains('"'+$key+'"')){throw 'Publisher key does not match the embedded public key'}
    $path=(Resolve-Path -LiteralPath $Package).Path
    if([IO.Path]::GetFileName($path) -notmatch '^DeskTwirl-\d+\.\d+\.\d+-x64\.zip$'){throw 'Unexpected asset name'}
    $bytes=[IO.File]::ReadAllBytes($path)
    $signature=$rsa.SignData($bytes,'SHA256')
    if(!$rsa.VerifyData($bytes,'SHA256',$signature)){throw 'Verification failed'}
    [IO.File]::WriteAllBytes("$path.sig",$signature)
    [IO.File]::WriteAllText("$path.sha256",(Get-FileHash -LiteralPath $path).Hash.ToLowerInvariant()+'  '+[IO.Path]::GetFileName($path)+[Environment]::NewLine,[Text.Encoding]::ASCII)
}finally{$rsa.Dispose()}
