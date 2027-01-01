# SPDX-FileCopyrightText: 2027 Windows fork contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
# Run from a Windows x64 console session. Never install or start a service.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$Qt,
    [Parameter(Mandatory)][string]$Ssl,
    [switch]$LargeFile
)
$ErrorActionPreference = 'Stop'
$src = Join-Path (Split-Path $PSScriptRoot -Parent) 'src\apps\deskflow-gui\bridge'
$bin = (Resolve-Path -LiteralPath (Join-Path $Build 'bin')).Path
$qtBin = (Resolve-Path -LiteralPath (Join-Path $Qt 'bin')).Path
$sslBin = (Resolve-Path -LiteralPath (Join-Path $Ssl 'bin')).Path
$qa = (New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('bridge-check-'+[guid]::NewGuid().ToString('N')))).FullName
$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$oldPath = $env:PATH
$env:PATH = "$qtBin;$sslBin;$oldPath"
$profilePath = Join-Path $qa 'BridgeService.ini'
Push-Location -LiteralPath $qa
try {
    $sourceFiles = (Get-ChildItem -LiteralPath $src -Filter '*.cs' -File).FullName
    foreach ($name in 'DeskflowUI.dll','BridgeSecurityCheck.exe','deskflow-server.exe') {
        Copy-Item -LiteralPath (Join-Path $bin $name) -Destination $qa
    }
    foreach ($test in @(
        @('LocalTransferCheck','TransferChecks','BRIDGE_ISOLATED_TEST'),
        @('UpdateCheck','UpdateChecks','BRIDGE_ISOLATED_TEST'),
        @('ClipboardCheck','ClipChecks','BRIDGE_ISOLATED_TEST,BRIDGE_CLIPBOARD_TEST'),
        @('DragMotionCheck','DragCheck','BRIDGE_ISOLATED_TEST')
    )) {
        $name,$entry,$flags = $test
        if ($LargeFile -and $name -eq 'LocalTransferCheck') {
            $flags += ',BRIDGE_LARGE_FILE_TEST'
        }
        Copy-Item -LiteralPath "$src\DeskflowBridge.exe.config" -Destination "$qa\$name.exe.config"
        & $csc /nologo /codepage:65001 /utf8output /platform:x64 /target:exe /optimize+ /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:Microsoft.CSharp.dll /r:System.IO.Compression.dll /r:System.Web.Extensions.dll /r:System.ServiceProcess.dll "/define:$flags" "/main:Pair.$entry" "/out:$qa\$name.exe" @sourceFiles "$PSScriptRoot\$name.cs"
        if ($LASTEXITCODE) { throw "Compilation failed for $name" }
        & "$qa\$name.exe"
        if ($LASTEXITCODE) { throw "$name failed" }
        if ($name -eq 'LocalTransferCheck' -and !$LargeFile) {
            foreach ($variant in 'tcp','fallback') {
                $trial=(New-Item -ItemType Directory -Path (Join-Path $qa $variant)).FullName
                Copy-Item -LiteralPath "$qa\$name.exe","$qa\$name.exe.config" -Destination $trial
                $mode=@('--tcp')
                if ($variant -eq 'fallback') { $mode+='--fallback' }
                Write-Output "TCP interrupted transfer / resume via $variant"
                & "$trial\$name.exe" @mode
                if ($LASTEXITCODE) { throw "$name failed in $variant" }
            }
        }
    }
    # The native harness creates only an isolated pipe with a random name.
    $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
    if ($sid -notmatch '^S-1-5-21-(\d+-){3}\d+$') { throw 'The IPC test needs a regular Windows console user.' }
    $testPolicy = @('[Service]', 'Role=server', 'Computer=TEST-A', 'Port=24800', 'Privilege=desktop', 'OperatorSid=') -join [Environment]::NewLine
    [IO.File]::WriteAllText($profilePath,$testPolicy+$sid)
    & "$qa\BridgeSecurityCheck.exe"
    if ($LASTEXITCODE) { throw 'IPC operator or native checks failed' }
    $wrong = $sid -replace '-\d+$','-0'
    [IO.File]::WriteAllText($profilePath,$testPolicy+$wrong)
    & "$qa\BridgeSecurityCheck.exe" --expect-denied
    if ($LASTEXITCODE) { throw 'IPC refusal check failed' }
} finally {
    Pop-Location
    $env:PATH = $oldPath
    if (Test-Path -LiteralPath $profilePath) { Remove-Item -LiteralPath $profilePath -Force }
    $full = (Resolve-Path -LiteralPath $qa).Path
    if ((Split-Path $full -Parent) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        (Split-Path $full -Leaf) -match '^bridge-check-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $full -Recurse -Force
    }
}
