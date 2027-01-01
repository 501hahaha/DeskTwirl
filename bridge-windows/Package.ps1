# SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
# SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
[CmdletBinding()]
param(
 [Parameter(Mandatory)][string]$Build,
 [Parameter(Mandatory)][string]$Qt,
 [Parameter(Mandatory)][string]$Ssl,
 [Parameter(Mandatory)][string]$Notices,
 [Parameter(Mandatory)][string]$Output,
 [Parameter(Mandatory)][string]$Zip
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$Output=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output).TrimEnd('\')
$Zip=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Zip)
if ($Zip.StartsWith($Output+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Place the zip outside the staging directory.' }
$bin=Join-Path $Build 'bin'
if ((Test-Path -LiteralPath $Output) -or (Test-Path -LiteralPath $Zip)){ throw 'Specify a new output directory and zip.' }
New-Item -ItemType Directory -Path $Output | Out-Null
foreach ($file in 'DeskTwirl.exe','DeskTwirl.exe.config','DeskflowUI.dll','deskflow-client.exe','deskflow-server.exe','deskflow-daemon.exe'){
 Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $Output
}
foreach ($file in 'Qt6Core.dll','Qt6Gui.dll','Qt6Network.dll','Qt6Svg.dll','Qt6Widgets.dll'){
 Copy-Item -LiteralPath (Join-Path $Qt "bin\$file") -Destination $Output
}
foreach ($file in 'libcrypto-3-x64.dll','libssl-3-x64.dll'){
 Copy-Item -LiteralPath (Join-Path $Ssl "bin\$file") -Destination $Output
}
$license=Join-Path (Split-Path -Parent $Ssl) 'info\licenses\LICENSE.txt'
if(!(Test-Path -LiteralPath $license -PathType Leaf)){throw 'Missing OpenSSL license. Check the dependency layout.'}
Copy-Item -LiteralPath $license -Destination "$Output\OpenSSL-LICENSE.txt"
Copy-Item -LiteralPath $Notices -Destination "$Output\THIRD-PARTY.txt"
foreach ($file in 'platforms\qwindows.dll','imageformats\qico.dll','imageformats\qjpeg.dll','imageformats\qsvg.dll','iconengines\qsvgicon.dll','styles\qmodernwindowsstyle.dll','tls\qopensslbackend.dll','tls\qschannelbackend.dll','tls\qcertonlybackend.dll','networkinformation\qnetworklistmanager.dll'){
 $dest=Join-Path $Output $file
 [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))|Out-Null
 Copy-Item -LiteralPath (Join-Path $Qt "plugins\$file") -Destination $dest
}
Copy-Item -LiteralPath "$root\LICENSE","$root\LICENSES","$root\NOTICE.md","$root\SECURITY.md" -Destination $Output -Recurse
# The standalone service payload requires the exception at the runtime root.
Copy-Item -LiteralPath "$root\LICENSES\LicenseRef-OpenSSL-Exception.txt" -Destination "$Output\LICENSE_EXCEPTION"
if (Test-Path -LiteralPath "$PSScriptRoot\README.md") {Copy-Item -LiteralPath "$PSScriptRoot\README.md" -Destination $Output}
Get-ChildItem -LiteralPath $Output -File -Recurse | Where-Object Name -ne "sha256.csv" | ForEach-Object {
 [pscustomobject]@{Path=[IO.Path]::GetRelativePath($Output,$_.FullName);SHA256=(Get-FileHash -LiteralPath $_.FullName).Hash}
} | Export-Csv -LiteralPath "$Output\sha256.csv" -Encoding UTF8
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($Output,$Zip,[IO.Compression.CompressionLevel]::Optimal,$false)
Get-FileHash -LiteralPath $Zip|Format-List Hash,Path
