<#
.SYNOPSIS
    Compiles a standalone Windows screensaver (WingedBreakfast.scr) from WingedBreakfast.cs
    and the sprites in .\sprites, using the C# compiler built into the .NET Framework.
    The sprites are embedded, so the .scr is a single file.

.EXAMPLE
    .\Build-WingedBreakfast.ps1
    Builds WingedBreakfast.scr in this folder.
.EXAMPLE
    .\Build-WingedBreakfast.ps1 -Test
    Builds, then runs it in a resizable window (Esc closes).
.EXAMPLE
    .\Build-WingedBreakfast.ps1 -Install
    Builds, then opens Screen Saver Settings with it selected as the current screensaver.
#>
[CmdletBinding()]
param(
    [switch]$Test,
    [switch]$Install
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$out = Join-Path $root 'WingedBreakfast.scr'
$source = Join-Path $root 'WingedBreakfast.cs'

$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) { $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe' }
if (-not (Test-Path $csc)) { throw 'Could not find csc.exe from .NET Framework 4.' }

$sprites = Get-ChildItem (Join-Path $root 'sprites') -Filter '*.png' |
    Where-Object { $_.Name -like 'flap_*' -or $_.Name -like 'toast_*' }
if ($sprites.Count -lt 13) { throw "Expected 8 flap frames and 5 toast sprites in .\sprites, found $($sprites.Count)." }

$cscArgs = @(
    '/nologo', '/target:winexe', '/optimize+', '/platform:anycpu',
    "/out:$out",
    '/r:System.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll'
)
foreach ($s in $sprites) { $cscArgs += "/resource:$($s.FullName),$($s.Name)" }
$cscArgs += $source

& $csc @cscArgs
if ($LASTEXITCODE -ne 0) { throw "csc failed with exit code $LASTEXITCODE." }
Write-Host "Built $out ($([math]::Round((Get-Item $out).Length / 1MB, 1)) MB)"

if ($Test) { Start-Process $out -ArgumentList '/w' }
if ($Install) { Start-Process 'rundll32.exe' -ArgumentList "desk.cpl,InstallScreenSaver $out" }
