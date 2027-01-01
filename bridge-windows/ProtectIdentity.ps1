# SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
# Restrict only the existing Deskflow identity file. Never export key material.
param([Parameter(Mandatory)][string]$BackupDir)
$ErrorActionPreference='Stop'
$service=Get-CimInstance -ClassName Win32_Service -Filter "Name='Deskflow'"
$program=Split-Path ($service.PathName.Trim('"')) -Parent
$profile=Join-Path $program 'BridgeService.ini'
$sid=([Security.Principal.WindowsIdentity]::GetCurrent()).User
if ((Get-Content -LiteralPath $profile) -notcontains "OperatorSid=$($sid.Value)"){throw 'Profile owner mismatch'}
$pem=Join-Path $env:ProgramData 'Deskflow\tls\deskflow.pem'
foreach($path in $pem,(Split-Path $pem),(Split-Path (Split-Path $pem))){
  if((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Unexpected reparse point'}
}
$acl=Get-Acl -LiteralPath $pem
if($acl.GetOwner([Security.Principal.SecurityIdentifier]).Value -ne $sid.Value){throw 'Review nonstandard owner before changing permissions'}
$allowed=@($sid.Value,'S-1-5-18','S-1-5-32-544')
$backup=Join-Path $BackupDir 'identity-before.sddl'
if(!(Test-Path -LiteralPath $backup)){$acl.Sddl | Set-Content -LiteralPath $backup -Encoding ascii}
$acl.SetAccessRuleProtection($true,$false)
foreach($rule in $acl.GetAccessRules($true,$false,[Security.Principal.SecurityIdentifier])){
    if($rule.AccessControlType -eq 'Allow' -and $rule.IdentityReference.Value -notin $allowed){$acl.RemoveAccessRuleSpecific($rule)}
}
foreach($id in $allowed){
  $principal=[Security.Principal.SecurityIdentifier]::new($id)
  $acl.SetAccessRule([Security.AccessControl.FileSystemAccessRule]::new($principal,'FullControl','Allow'))
}
Set-Acl -LiteralPath $pem -AclObject $acl
$current=Get-Acl -LiteralPath $pem
$actual=@($current.GetAccessRules($true,$true,[Security.Principal.SecurityIdentifier])| Where-Object AccessControlType -eq 'Allow' | ForEach-Object {$_.IdentityReference.Value})
if(!$current.AreAccessRulesProtected -or (Compare-Object $allowed $actual)){throw 'Unexpected resulting permissions'}
Write-Output 'PASS identity access restricted to operator, SYSTEM and administrators'
