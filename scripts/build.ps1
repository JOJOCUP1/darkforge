param([string]$BuildDir = "build", [string]$JucePath = "", [int]$Jobs = 4)
$ErrorActionPreference = "Stop"
$source = Split-Path -Parent $PSScriptRoot
if (-not $JucePath) { $JucePath = Join-Path $source "third_party\JUCE" }
if (-not (Test-Path (Join-Path $JucePath "CMakeLists.txt"))) { throw "The full source package includes third_party/JUCE. Supply -JucePath for another checkout of JUCE 8.0.12." }
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "Install free Visual Studio Build Tools with Desktop development with C++ and Windows SDK." }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "MSVC x64 tools are missing. Install the C++ desktop workload." }
$dev = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
# Import the compiler environment into this PowerShell process.
$environment = & cmd.exe /d /c ('call "' + $dev + '" -arch=x64 -host_arch=x64 >nul && set')
if ($LASTEXITCODE) { throw "Could not initialize the Microsoft compiler environment." }
foreach ($entry in $environment) { if ($entry -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($matches[1],$matches[2],"Process") } }
$compiler = (Get-Command cl.exe -ErrorAction Stop).Source
$linker = Join-Path (Split-Path -Parent $compiler) "link.exe"
$librarian = Join-Path (Split-Path -Parent $compiler) "lib.exe"
$build = if ([IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $source $BuildDir }
& cmake -S $source -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DJUCE_PATH=$JucePath" "-DCMAKE_C_COMPILER=$compiler" "-DCMAKE_CXX_COMPILER=$compiler" "-DCMAKE_LINKER=$linker" "-DCMAKE_AR=$librarian"
if ($LASTEXITCODE) { throw "CMake configuration failed" }
& cmake --build $build --config Release --parallel $Jobs
if ($LASTEXITCODE) { throw "Compilation failed" }
& ctest --test-dir $build -C Release --output-on-failure
if ($LASTEXITCODE) { throw "Tests failed" }
Write-Output "Built application: $build\DARKFORGE_artefacts\Release\DARKFORGE.exe"


