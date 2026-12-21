<#
.SYNOPSIS
    Builds the Android TV screensaver (WingedBreakfast-tv.apk) without Gradle, using the
    Android SDK build tools directly: aapt2, javac, d8, zipalign, apksigner.
    Sprites are copied from ..\sprites. The APK is signed with the Android debug key,
    which is fine for sideloading onto your own TV.
.EXAMPLE
    .\Build-AndroidTv.ps1
.EXAMPLE
    .\Build-AndroidTv.ps1 -Install
    Builds, then installs on the device adb is connected to and selects it as the screensaver.
#>
[CmdletBinding()]
param([switch]$Install)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$pkg = 'com.wingedbreakfast.screensaver'

$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
$bt = Get-ChildItem (Join-Path $sdk 'build-tools') -Directory | Sort-Object { [version]$_.Name } | Select-Object -Last 1
$platform = Get-ChildItem (Join-Path $sdk 'platforms') -Directory | Sort-Object { [int]($_.Name -replace '\D') } | Select-Object -Last 1
$androidJar = Join-Path $platform.FullName 'android.jar'
$jbr = 'C:\Program Files\Android\Android Studio\jbr'
if (-not (Test-Path "$jbr\bin\javac.exe")) { $jbr = $env:JAVA_HOME }
if (-not $jbr -or -not (Test-Path "$jbr\bin\javac.exe")) { throw 'No JDK found (looked for Android Studio jbr, then JAVA_HOME).' }
$env:JAVA_HOME = $jbr
$env:PATH = "$jbr\bin;$env:PATH"

function Invoke-Tool([string]$exe, [string[]]$toolArgs) {
    & $exe @toolArgs
    if ($LASTEXITCODE -ne 0) { throw "$([IO.Path]::GetFileName($exe)) failed with exit code $LASTEXITCODE." }
}

$build = Join-Path $root 'build'
if (Test-Path $build) { Remove-Item $build -Recurse -Force }
New-Item -ItemType Directory -Force "$build\gen", "$build\classes", "$build\dex" | Out-Null

# Sprites come from the shared folder so there is one copy of the artwork.
$drawable = Join-Path $root 'res\drawable-nodpi'
Get-ChildItem (Join-Path $root '..\sprites') -Filter '*.png' |
    Where-Object { $_.Name -like 'flap_*' -or $_.Name -like 'toast_*' } |
    Copy-Item -Destination $drawable -Force

Invoke-Tool "$($bt.FullName)\aapt2.exe" @('compile', '--dir', (Join-Path $root 'res'), '-o', "$build\res.zip")
Invoke-Tool "$($bt.FullName)\aapt2.exe" @('link', '-o', "$build\base.apk", '-I', $androidJar,
    '--manifest', (Join-Path $root 'AndroidManifest.xml'), '--java', "$build\gen",
    '--min-sdk-version', '21', '--target-sdk-version', '34', '--version-code', '1', '--version-name', '1.0',
    "$build\res.zip")

$sources = Get-ChildItem (Join-Path $root 'src'), "$build\gen" -Recurse -Filter '*.java' | ForEach-Object FullName
Invoke-Tool "$jbr\bin\javac.exe" (@('-nowarn', '-Xlint:-options', '-source', '8', '-target', '8',
    '-bootclasspath', $androidJar, '-d', "$build\classes") + $sources)

$classes = Get-ChildItem "$build\classes" -Recurse -Filter '*.class' | ForEach-Object FullName
Invoke-Tool "$($bt.FullName)\d8.bat" (@('--lib', $androidJar, '--min-api', '21', '--output', "$build\dex") + $classes)

# Add classes.dex to the APK, then align and sign.
Push-Location "$build\dex"
try { Invoke-Tool "$($bt.FullName)\aapt.exe" @('add', "$build\base.apk", 'classes.dex') | Out-Null } finally { Pop-Location }
$apk = Join-Path $root 'WingedBreakfast-tv.apk'
Invoke-Tool "$($bt.FullName)\zipalign.exe" @('-f', '4', "$build\base.apk", "$build\aligned.apk")
$keystore = Join-Path $env:USERPROFILE '.android\debug.keystore'
if (-not (Test-Path $keystore)) {
    Invoke-Tool "$jbr\bin\keytool.exe" @('-genkeypair', '-keystore', $keystore, '-storepass', 'android', '-keypass', 'android',
        '-alias', 'androiddebugkey', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=Android Debug,O=Android,C=US')
}
Invoke-Tool "$($bt.FullName)\apksigner.bat" @('sign', '--ks', $keystore, '--ks-pass', 'pass:android', '--key-pass', 'pass:android',
    '--ks-key-alias', 'androiddebugkey', '--out', $apk, "$build\aligned.apk")
Write-Host "Built $apk ($([math]::Round((Get-Item $apk).Length / 1MB, 1)) MB)"

if ($Install) {
    $adb = Join-Path $sdk 'platform-tools\adb.exe'
    Invoke-Tool $adb @('install', '-r', $apk)
    Invoke-Tool $adb @('shell', 'settings', 'put', 'secure', 'screensaver_components', "$pkg/.ToasterDream")
    Invoke-Tool $adb @('shell', 'settings', 'put', 'secure', 'screensaver_enabled', '1')
    Write-Host 'Installed and selected as the screensaver.'
}
