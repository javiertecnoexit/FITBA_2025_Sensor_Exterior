#  flashear.ps1 — Borra el flash y carga el firmware en la estación exterior
#
#  Uso:  .\flashear.ps1 -Port COM20
#
#  Importante: se borra TODO el flash antes de cargar, para limpiar cualquier
#  firmware previo (por ejemplo, un proyecto MicroPython antiguo).

param(
    [Parameter(Mandatory = $true)]
    [string]$Port
)

$ErrorActionPreference = "Stop"

$cli     = Join-Path $env:LOCALAPPDATA "arduino-cli-bundle\arduino-cli.exe"
$esptool = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA "Arduino15\packages\esp32") `
            -Filter "esptool.exe" -Recurse -ErrorAction SilentlyContinue |
            Select-Object -First 1 -ExpandProperty FullName

if (!(Test-Path $cli)) {
    Write-Error "No se encontró arduino-cli. Ejecuta primero .\instalar_toolchain.ps1"
}

$here   = Split-Path -Parent $MyInvocation::MyCommand.Path
$repo   = Split-Path -Parent $here
$sketch = Join-Path $repo "firmware\sensor_exterior"
$build  = Join-Path $repo "build"
$fqbn   = "esp32:esp32:esp32:PartitionScheme=min_spiffs"

# --- Compilar (asegura binarios al día) ---
Write-Output "[1/2] Compilando..."
& $cli compile --fqbn $fqbn --warnings all --build-path $build $sketch
if ($LASTEXITCODE -ne 0) { Write-Error "Compilacion fallida." }

# --- Borrar flash ---
if ($esptool) {
    Write-Output "[2/2] Borrando flash completo en $Port..."
    & $esptool --port $Port erase-flash
} else {
    Write-Output "[2/2] esptool no encontrado; se omite el borrado (arduino-cli igual reescribe el area de la app)."
}

# --- Cargar ---
Write-Output "Cargando firmware..."
& $cli upload --fqbn $fqbn --port $Port --build-path $build $sketch

if ($LASTEXITCODE -eq 0) {
    Write-Output ""
    Write-Output "Firmware cargado. La placa se reinició."
    Write-Output "Abre el monitor serie a 115200 baud para ver el arranque."
} else {
    Write-Error "La carga fallo (codigo $LASTEXITCODE)."
}
