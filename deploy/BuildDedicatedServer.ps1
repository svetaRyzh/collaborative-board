param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [string]$ArchiveDir = "$PSScriptRoot\artifact"
)
$ErrorActionPreference = 'Stop'
$EngineRoot = (Resolve-Path -LiteralPath $EngineRoot).Path
$engine = Join-Path $EngineRoot 'Engine'
if (Test-Path (Join-Path $engine 'Build\InstalledBuild.txt')) {
    throw 'The installed Launcher engine cannot build the dedicated server. Specify a compatible UE 5.9 source build.'
}
if (-not $env:LINUX_MULTIARCH_ROOT) {
    throw 'Install the UE 5.9 Linux cross-compilation toolchain and open a new PowerShell.'
}
$uat = Join-Path $engine 'Build\BatchFiles\RunUAT.bat'
if (-not (Test-Path $uat)) { throw "RunUAT not found: $uat" }
$project = (Resolve-Path "$PSScriptRoot\..\BoardPrediction\BoardPrediction.uproject").Path
New-Item -ItemType Directory -Force $ArchiveDir | Out-Null
$archive = (Resolve-Path $ArchiveDir).Path
& $uat BuildCookRun "-project=$project" -noP4 -server -noclient -serverplatform=Linux -serverconfig=Development -build -cook -stage -pak -package -archive "-archivedirectory=$archive" -utf8output
if ($LASTEXITCODE -ne 0) { throw "BuildCookRun failed: $LASTEXITCODE" }
$binary = Join-Path $archive 'LinuxServer\BoardPrediction\Binaries\Linux\BoardPredictionServer'
if (-not (Test-Path $binary -PathType Leaf)) { throw "Expected server binary missing: $binary" }
Write-Host "Linux server package: $archive\LinuxServer"
