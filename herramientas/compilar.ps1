#  compilar.ps1 — Compila el firmware de la estación exterior
#
#  Uso:  .\compilar.ps1 [-WarningLevel all]
#
#  Genera los binarios en .\build.

param(
    [string]$WarningLevel = "all"
)

$ErrorActionPreference = "Stop"

# Localizar arduino-cli (bundle instalado por instalar_toolchain.ps1)
$cli = Join-Path $env:LOCALAPPDATA "arduino-cli-bundle\arduino-cli.exe"
if (!(Test-Path $cli)) {
    Write-Error "No se encontró arduino-cli. Ejecuta primero .\instalar_toolchain.ps1"
}

# Rutas relativas a este script
$here   = Split-Path -Parent $MyInvocation::MyCommand.Path
$repo   = Split-Path -Parent $here
$sketch = Join-Path $repo "firmware\sensor_exterior"
$build  = Join-Path $repo "build"

$fqbn = "esp32:esp32:esp32:PartitionScheme=min_spiffs"

Write-Output "Compilando $sketch"
Write-Output "FQBN: $fqbn"
& $cli compile --fqbn $fqbn --warnings $WarningLevel --build-path $build $sketch

if ($LASTEXITCODE -eq 0) {
    Write-Output ""
    Write-Output "Compilacion OK. Binarios en: $build"
    Write-Output "Siguiente paso:  .\flashear.ps1 -Port COMx"
} else {
    Write-Error "La compilacion fallo (codigo $LASTEXITCODE)."
}
