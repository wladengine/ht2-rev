[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameExe,
    [switch]$Clean,
    [switch]$Check,
    [string]$VcDir,
    [string]$SdkRoot,
    [string]$SdkVersion = '10.0.26100.0',
    [string]$Python = 'python',
    [string]$LogPath,
    [string]$Sdl3Sdk,
    [switch]$VulkanRoad,
    [switch]$DriveFixture
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\windows-toolchain.ps1"
$repo = (Resolve-Path "$PSScriptRoot\..").Path
$GameExe = (Resolve-Path -LiteralPath $GameExe).Path
$configuration = 'build'
$makefile = '..\..\Makefile'
$cleanTarget = 'distclean'
$exeName = 'king.exe'
if ($VulkanRoad -and (!$Sdl3Sdk -or $DriveFixture)) { throw '-VulkanRoad requires an SDL3 driving build' }
if ($DriveFixture -and !$Sdl3Sdk) { throw '-DriveFixture requires -Sdl3Sdk' }
if ($Sdl3Sdk) {
    if ($Check) { throw 'Use -Check with the reference build' }
    $Sdl3Sdk = (Resolve-Path -LiteralPath $Sdl3Sdk).Path
    $configuration = if ($DriveFixture) {'build-sdl-fixture'} elseif ($VulkanRoad) {'build-sdl-vulkan'} else {'build-sdl'}
    $makefile = '..\..\tools\sdl-drive.mak'
    $cleanTarget = 'sdl-clean'
    $exeName = 'king-drive.exe'
}
$buildDir = "$repo\.local\$configuration"
foreach ($outputDirectory in 'build', 'build-sdl', 'build-sdl-fixture', 'build-sdl-vulkan') {
    if ($GameExe.StartsWith("$repo\.local\$outputDirectory\", 'OrdinalIgnoreCase')) {
        throw 'GameExe must be an original game EXE, not the build output.'
    }
}
$tc = Resolve-WindowsToolchain -VcDir $VcDir -SdkRoot $SdkRoot -SdkVersion $SdkVersion -Python $Python
if (!$LogPath) { $LogPath = "$repo\.local\logs\$configuration-$(Get-Date -Format yyyyMMdd-HHmmss-fff).log" }
$LogPath = [IO.Path]::GetFullPath($LogPath)
New-Item -ItemType Directory -Force (Split-Path $LogPath) | Out-Null
$manifestPath = "$LogPath.json"
$configPath = "$buildDir\build-config.json"
New-Item -ItemType Directory -Force $buildDir | Out-Null
$config = [ordered]@{ toolchain=$tc; makefile=(Get-FileHash "$repo\Makefile").Hash }
if ($Sdl3Sdk) {
    $config.sdlMakefile = (Get-FileHash "$repo/tools/sdl-drive.mak").Hash
    $config.sdk = $Sdl3Sdk
    $config.sdlDll = (Get-FileHash "$Sdl3Sdk/lib/x86/SDL3.dll").Hash
    $config.sdlImport = (Get-FileHash "$Sdl3Sdk/lib/x86/SDL3.lib").Hash
    $config.fixture = [bool]$DriveFixture
}
$configJson = $config | ConvertTo-Json -Depth 5
Push-Location $buildDir
try {
    $commit = (& git rev-parse HEAD).Trim()
    if ($LASTEXITCODE) { throw 'Cannot identify source commit' }
    $dirty = @(& git status --porcelain)
    $manifest = [ordered]@{ status='running'; commit=$commit; dirty=$dirty; started=(Get-Date -Format o); toolchain=$tc; gameExe=$GameExe; gameSha256=(Get-FileHash -LiteralPath $GameExe).Hash; clean=[bool]$Clean; log=$LogPath }
    $manifest | ConvertTo-Json -Depth 6 | Set-Content $manifestPath -Encoding UTF8
    $makeArgs = $tc.MakeArgs + "GAME_EXE=$GameExe"
    if ($Sdl3Sdk) {
        $makeArgs += "SDL3SDK=$Sdl3Sdk"
        if ($VulkanRoad) { $makeArgs += 'VULKAN_ROAD=1'; $manifest.vulkanRoad = $true }
        if ($DriveFixture) { $makeArgs += 'FIXTUREFLAG=/DHT2_DRIVE_FIXTURE' }
        $manifest.sdl = $config
    }
    $previous = if (Test-Path $configPath) { Get-Content $configPath -Raw } else { '' }
    if ($Clean -or $previous.Trim() -ne $configJson.Trim()) {
        "Cleaning known build artifacts (resources included)." | Tee-Object -FilePath $LogPath
        & $tc.NMake /nologo /f $makefile @makeArgs $cleanTarget 2>&1 | Tee-Object -FilePath $LogPath -Append
        if ($LASTEXITCODE) { throw "nmake distclean failed: $LASTEXITCODE" }
    }
    $configJson | Set-Content $configPath -Encoding UTF8
    $target = if ($Sdl3Sdk) { 'sdl-game' } elseif ($Check) { 'check' } else { 'build' }
    & $tc.NMake /nologo /f $makefile @makeArgs $target 2>&1 | Tee-Object -FilePath $LogPath -Append
    if ($LASTEXITCODE) { throw "nmake build failed: $LASTEXITCODE (see $LogPath)" }
    $manifest.target = $target
    $manifest.status = 'success'
    $manifest.exeSha256 = (Get-FileHash $exeName).Hash
    $manifest.resource = Get-Content king.res.json -Raw | ConvertFrom-Json
    $manifest.finished = Get-Date -Format o
    $manifest | ConvertTo-Json -Depth 6 | Set-Content $manifestPath -Encoding UTF8
    "Built $buildDir\$exeName; SHA256=$($manifest.exeSha256)"
} catch {
    if ($manifest) {
        $manifest.status='error'; $manifest.error=$_.Exception.Message
        $manifest | ConvertTo-Json -Depth 6 | Set-Content $manifestPath -Encoding UTF8
    }
    throw
} finally { Pop-Location }
