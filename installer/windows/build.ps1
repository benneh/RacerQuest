# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds RacerQuest-Setup.exe with the C# compiler included in Windows.
# Example: .\build.ps1 -Apk ..\..\dist\RacerQuest-v1.0.0-code207.apk -AndroidSdk C:\Android\Sdk
param(
    [Parameter(Mandatory)] [string] $Apk,
    [string] $AndroidSdk = $env:ANDROID_HOME,
    [string] $JavaHome = $env:JAVA_HOME,
    # Use a version whose source Google has tagged, so the matching source can be published too.
    [string] $PlatformTools,
    [string] $Output,
    # Only for builds signed with your own key.
    [string] $SignerSha256 = 'a3ebd7aa0bf333a6476069bd3664bdeeeb3e7551ca7a0e1b2537585be3f813a9',
    [switch] $Tests
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = (Resolve-Path "$here\..\..").Path
$work = "$here\build"
if (-not $Output) { $Output = "$here\dist\RacerQuest-Setup.exe" }
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$Apk = (Resolve-Path $Apk).Path
if (-not $PlatformTools) { $PlatformTools = "$here\third-party\platform-tools-35.0.2\platform-tools" }
$PlatformTools = (Resolve-Path $PlatformTools).Path
$buildTools = (Get-ChildItem "$AndroidSdk\build-tools" -Directory | Sort-Object { [version]($_.Name -replace '-.*') } | Select-Object -Last 1).FullName
New-Item -ItemType Directory -Force $work, (Split-Path $Output) | Out-Null

# The APK must be the real, release-signed app, new enough to accept both stores' versions.
$badging = (& "$buildTools\aapt2.exe" dump badging $Apk) -join "`n"
if ($badging -notmatch "package: name='com\.benhacks\.racerquest' versionCode='(\d+)' versionName='([^']+)'") { throw 'This is not the RacerQuest APK.' }
$code = [int]$Matches[1]; $version = "$($Matches[2]) ($code)"
if ($code -lt 207) { throw "APK build $code does not accept the Steam version. Use build 207 or later." }
if ($badging -match 'application-debuggable') { throw 'This is a development APK.' }
$env:JAVA_HOME = $JavaHome
$signer = (& "$buildTools\apksigner.bat" verify --print-certs $Apk) -join "`n"
if ($LASTEXITCODE -ne 0 -or $signer -notmatch "certificate SHA-256 digest: $SignerSha256") { throw 'The APK is not signed with the expected release key.' }

# One source of truth for the supported game: the app's own importer.
$java = Get-Content "$root\android\src\org\racerquest\app\GameExecutable.java" -Raw
function Read-Constant([string] $Name, [string] $Pattern) {
    if ($java -notmatch "\b$Name\s*=\s*$Pattern") { throw "GameExecutable.java no longer defines $Name as expected." }
    $Matches[1]
}
$hash = '"([0-9a-f]+)"'; $address = '(0x[0-9a-f]+)'
Set-Content "$work\Generated.cs" -Encoding utf8 -Value @"
namespace RacerQuestSetup {
    static class BuildInfo { public const string Version = "$version"; }
    static class ExpectedGame {
        public const string GogMd5 = "$(Read-Constant GOG_MD5 $hash)";
        public const uint Constants = $(Read-Constant CONSTANTS $address), ConstantsEnd = $(Read-Constant CONSTANTS_END $address);
        public const string ConstantsSha256 = "$(Read-Constant CONSTANTS_SHA256 $hash)";
        public const uint Tables = $(Read-Constant TABLES $address), TablesEnd = $(Read-Constant TABLES_END $address);
        public const string TablesSha256 = "$(Read-Constant TABLES_SHA256 $hash)";
    }
}
"@

# Logo and icon, from the app's own thumbnail.
Add-Type -AssemblyName System.Drawing
$source = [Drawing.Image]::FromFile("$root\android\res\mipmap-xxxhdpi\ic_launcher.png")
$square = New-Object Drawing.Bitmap 256, 256
$canvas = [Drawing.Graphics]::FromImage($square)
$canvas.InterpolationMode = 'HighQualityBicubic'
$canvas.DrawImage($source, 0, 0, 256, 256)
$canvas.Dispose(); $source.Dispose()
$square.Save("$work\logo.png", [Drawing.Imaging.ImageFormat]::Png); $square.Dispose()
$png = [IO.File]::ReadAllBytes("$work\logo.png")
$icon = New-Object IO.BinaryWriter ([IO.File]::Create("$work\app.ico"))
$icon.Write([byte[]](0,0, 1,0, 1,0,  0,0,0,0, 1,0, 32,0))
$icon.Write([uint32]$png.Length); $icon.Write([uint32]22); $icon.Write($png); $icon.Dispose()

# adb is Apache 2.0 but has libusb (LGPL 2.1) built in, so the notices and source details travel with it.
$adbRevision = [regex]::Match((Get-Content "$platformTools\source.properties" -Raw), 'Pkg\.Revision=(\S+)').Groups[1].Value
if (-not $adbRevision) { throw 'The platform-tools revision is unknown.' }
(Get-Content "$here\THIRD-PARTY.txt" -Raw).Replace('@ADB@', $adbRevision) | Set-Content "$work\THIRD-PARTY.txt" -Encoding utf8
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
Remove-Item "$work\payload.zip" -ErrorAction Ignore
$zip = [IO.Compression.ZipFile]::Open("$work\payload.zip", 'Create')
$payload = [ordered]@{ 'RacerQuest.apk' = $Apk; 'LICENSE-RacerQuest.txt' = "$root\LICENSE"; 'NOTICE-adb.txt' = "$platformTools\NOTICE.txt"; 'THIRD-PARTY.txt' = "$work\THIRD-PARTY.txt" }
foreach ($name in 'adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll') { $payload[$name] = "$platformTools\$name" }
foreach ($name in $payload.Keys) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $payload[$name], $name, 'Optimal') }
$zip.Dispose()

$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$wpf = Split-Path $csc | Join-Path -ChildPath WPF
$common = @('/nologo', '/optimize+', '/warn:4', '/warnaserror+', '/platform:anycpu', '/codepage:65001', "/lib:$wpf",
    '/r:System.dll', '/r:System.Core.dll', '/r:System.Management.dll', '/r:System.IO.Compression.dll', '/r:System.IO.Compression.FileSystem.dll',
    '/r:System.Xaml.dll', '/r:WindowsBase.dll', '/r:PresentationCore.dll', '/r:PresentationFramework.dll', '/r:System.Runtime.dll',
    '/r:System.Threading.Tasks.dll', "/resource:$here\MainWindow.xaml,MainWindow.xaml", "/resource:$work\logo.png,logo.png")
$sources = "$here\Core.cs", "$here\App.cs", "$work\Generated.cs"
Set-Content "$work\Assembly.cs" -Encoding utf8 -Value @"
[assembly: System.Reflection.AssemblyTitle("RacerQuest Setup")]
[assembly: System.Reflection.AssemblyProduct("RacerQuest")]
[assembly: System.Reflection.AssemblyVersion("1.0.$code.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("$version")]
"@
& $csc @common /target:winexe "/out:$Output" "/win32icon:$work\app.ico" "/win32manifest:$here\app.manifest" "/resource:$work\payload.zip,payload.zip" @sources "$work\Assembly.cs"
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
if ($Tests) {
    & $csc /nologo /target:exe "/out:$work\adb.exe" "$here\tests\FakeAdb.cs"
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
    & $csc @common /target:exe /main:RacerQuestSetup.InstallerTests "/out:$work\InstallerTests.exe" @sources "$here\tests\InstallerTests.cs"
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
}
Get-Item $Output | Select-Object FullName, Length, @{ n = 'SHA256'; e = { (Get-FileHash $_).Hash.ToLower() } } | Format-List
