#  instalar_toolchain.ps1 — Prepara arduino-cli + ESP32 para la estación exterior
#
#  Descarga arduino-cli (bundle), instala el core esp32 y las librerías
#  necesarias. Idéntico al toolchain del proyecto sensor_tres_niveles.
#
#  Uso:  .\instalar_toolchain.ps1

$ErrorActionPreference = "Stop"

$tools = Join-Path $env:LOCALAPPDATA "arduino-cli-bundle"
$cli   = Join-Path $tools "arduino-cli.exe"
New-Item -ItemType Directory -Force -Path $tools | Out-Null

# --- 1. arduino-cli ---
if (!(Test-Path $cli)) {
    Write-Output "[1/4] Descargando arduino-cli..."
    $zip = Join-Path $tools "arduino-cli.zip"
    Invoke-WebRequest -Uri "https://downloads.arduino.cc/arduino-cli/arduino-cli_latest_Windows_64bit.zip" -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath $tools -Force
    Remove-Item $zip
} else {
    Write-Output "[1/4] arduino-cli ya descargado."
}

# --- 2. Configuración ---
Write-Output "[2/4] Inicializando configuracion..."
& $cli config init --overwrite | Out-Null
& $cli config set library.enable_unsafe_install true

# --- 3. Core ESP32 ---
Write-Output "[3/4] Instalando core esp32:esp32 (puede tardar)..."
& $cli core update-index
& $cli core install esp32:esp32

# --- 4. Librerías ---
Write-Output "[4/4] Instalando librerias TFT_eSPI y ArduinoJson..."
& $cli lib install TFT_eSPI ArduinoJson

Write-Output ""
Write-Output "Listo. Ahora ejecuta:  .\compilar.ps1"
