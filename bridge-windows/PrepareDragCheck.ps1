# SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
# Build only. The generated executable runs the integration checks in a fresh,
# independent directory on each machine, with matching private pipe names.
param([Parameter(Mandatory)][string]$Output,
      [string]$Runtime=(Join-Path $env:LOCALAPPDATA 'DeskflowBridge'))
$ErrorActionPreference='Stop'
$tag=[Guid]::NewGuid().ToString('N')
$qa=(New-Item -ItemType Directory -Path $Output).FullName
$source=Join-Path (Split-Path $PSScriptRoot -Parent) 'src\apps\deskflow-gui\bridge'
# Keep machine-specific pairing outside the distributable test directory.
Copy-Item -LiteralPath "$Runtime\libcrypto-3-x64.dll" -Destination $qa
# Deliberately fail if a replacement no longer matches the checked source.
$repl=@{
'LanChannel.cs'=@{ 'DeskflowBridge-LAN-v1-'="DeskflowBridge-DragCheck-$tag-"}
'DeskDrop.cs'=@{
'var p=pointer=new Pointer'='simulated=false;var p=pointer=new Pointer';
'edge.Strip(true);'='/* no real OLE strip */';
'if(!fromLeft)p.Start();'='if(!fromLeft){}';
'if(pointer==p)p.Start();'='if(pointer==p){}';
'if(!travelled)return DesktopFolder;'='return CheckedTarget();';
'return ResolvePoint(ScreenPoint());'='/* isolated destination */';
'void Preview(){'='void Preview(){} void UnusedPreview(){'}
'DragMotion.cs'=@{'internal void Start(){'='internal void Start(){throw new InvalidOperationException("QA no hook");} void UnusedStart(){'}
'CursorHandoff.cs'=@{'internal void ArmHandoff(){'='internal void ArmHandoff(){} void UnusedHandoff(){'}
}
foreach($f in (Get-ChildItem -LiteralPath $source -Filter '*.cs')){
    $s=[IO.File]::ReadAllText($f.FullName)
    if($repl.ContainsKey($f.Name)){
        foreach($k in $repl[$f.Name].Keys){
            if(!$s.Contains($k)){throw "Source changed in $($f.Name), expected $k"}
            $s=$s.Replace($k,$repl[$f.Name][$k])
        }
    }
    [IO.File]::WriteAllText("$qa\$($f.Name)",$s)
}
Copy-Item -LiteralPath "$PSScriptRoot\DragIntegration.cs" -Destination $qa
Copy-Item -LiteralPath "$source\DeskflowBridge.exe.config" -Destination "$qa\DragIntegration.exe.config"
Push-Location -LiteralPath $qa
try {
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /utf8output /platform:x64 /target:exe /define:BRIDGE_ISOLATED_TEST /optimize+ /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:Microsoft.CSharp.dll /r:System.IO.Compression.dll /r:System.Web.Extensions.dll /r:System.ServiceProcess.dll "/main:Pair.DragIntegration" "/out:DragIntegration.exe" '*.cs'
    if($LASTEXITCODE -ne 0){throw "Failed to compile isolated drag check"}
    Get-FileHash -LiteralPath .\DragIntegration.exe
} finally {Pop-Location}
