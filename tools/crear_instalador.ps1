# ============================================================================
# ⭐ CREA dist\VoxelWorld-Instalador.exe SIN PYTHON
# ============================================================================
# 2026-12-09, PEDIDO: "subelo a github y a la pagina web, y al juego en si".
# tools\crear_instalador.py hace lo mismo, pero en este equipo no hay Python.
# Este script es su gemelo en PowerShell (viene con Windows, como IExpress):
# lee del .py las MISMAS plantillas (instalar.ps1, desinstalar.ps1, lanzar.cmd
# y el .sed de IExpress) y las mismas reglas de que entra en el ZIP, asi que
# los dos no se pueden separar: se cambia el .py y este lo sigue.
#
#   powershell -ExecutionPolicy Bypass -File tools\crear_instalador.ps1
#
# Toma el VoxelWorld.exe mas reciente de build, build-port o build-vs.
# ============================================================================
param([string]$Raiz = (Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$py = [IO.File]::ReadAllText((Join-Path $Raiz 'tools\crear_instalador.py'))
function Plantilla([string]$nombre) {
    $m = [regex]::Match($py, "(?s)\n$nombre = r?""""""(.*?)""""""")
    if (-not $m.Success) { throw "No encuentro $nombre en crear_instalador.py" }
    return $m.Groups[1].Value
}
function Conjunto([string]$nombre) {
    $m = [regex]::Match($py, "(?s)\n$nombre = [\{\(](.*?)[\}\)]\r?\n")
    if (-not $m.Success) { throw "No encuentro $nombre en crear_instalador.py" }
    return @([regex]::Matches($m.Groups[1].Value, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value })
}
$INSTALAR = Plantilla 'INSTALAR'
$DESINSTALAR = Plantilla 'DESINSTALAR'
$SED = Plantilla 'SED'
$INCLUIR_RAIZ = Conjunto 'INCLUIR_RAIZ'
$EXCLUIR_DENTRO = Conjunto 'EXCLUIR_DENTRO'
$EXCLUIR_RUTAS = Conjunto 'EXCLUIR_RUTAS'
$LANZADOR = "@echo off`r`npowershell.exe -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File ""%~dp0instalar.ps1""`r`n"

$tmp = Join-Path ([IO.Path]::GetTempPath()) 'voxelworld_instalador'   # IExpress y los espacios no se llevan
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
New-Item -ItemType Directory -Force $tmp | Out-Null

$exe = @('build', 'build-port', 'build-vs') | ForEach-Object { Join-Path $Raiz "$_\bin\Release\VoxelWorld.exe" } |
       Where-Object { Test-Path $_ } | Get-Item | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) { throw 'Falta el juego: compila VoxelWorld en Release' }
Write-Output "Juego: $($exe.FullName) ($($exe.LastWriteTime))"

$zipRuta = Join-Path $tmp 'juego.zip'
$zip = [IO.Compression.ZipFile]::Open($zipRuta, 'Create')
$n = 0
try {
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $exe.FullName, 'VoxelWorld.exe', 'Optimal')
    $e = $zip.CreateEntry('desinstalar.ps1')
    $w = New-Object IO.StreamWriter($e.Open(), [Text.Encoding]::ASCII); $w.Write($DESINSTALAR); $w.Close()
    $raizLen = $Raiz.TrimEnd('\').Length + 1
    foreach ($carpeta in $INCLUIR_RAIZ) {
        $dir = Join-Path $Raiz $carpeta
        if (-not (Test-Path $dir)) { continue }
        foreach ($f in (Get-ChildItem -LiteralPath $dir -Recurse -File -Force | Sort-Object FullName)) {
            $rel = $f.FullName.Substring($raizLen) -replace '\\', '/'
            $partes = $rel -split '/'
            if (@($partes | Where-Object { $EXCLUIR_DENTRO -contains $_ -or $_ -eq '__pycache__' }).Count) { continue }
            if (@($EXCLUIR_RUTAS | Where-Object { $rel.StartsWith($_) }).Count) { continue }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $f.FullName, $rel, 'Optimal')
            $n++
        }
    }
} finally { $zip.Dispose() }
Write-Output "ZIP: $n archivos, $([math]::Round((Get-Item $zipRuta).Length / 1MB, 1)) MB"

[IO.File]::WriteAllText((Join-Path $tmp 'instalar.ps1'), $INSTALAR, [Text.Encoding]::ASCII)
[IO.File]::WriteAllText((Join-Path $tmp 'lanzar.cmd'), $LANZADOR, [Text.Encoding]::ASCII)
$generado = Join-Path $tmp 'instalador.exe'
# El .sed del .py usa format() de Python: {salida}, {tmp} y '\\' por '\'.
$sedTexto = $SED.Replace('{salida}', $generado).Replace('{tmp}', $tmp.TrimEnd('\')).Replace('\\', '\')
$sed = Join-Path $tmp 'instalador.sed'
[IO.File]::WriteAllText($sed, $sedTexto, [Text.Encoding]::ASCII)

# IExpress da un codigo de salida poco fiable: se mira si salio el archivo.
# Sin comillas en la ruta del .sed: con ellas IExpress sale con 1 sin hacer nada.
Start-Process -FilePath iexpress.exe -ArgumentList '/N', '/Q', $sed -WorkingDirectory $tmp -Wait -NoNewWindow
if (-not (Test-Path $generado)) { throw 'IExpress no genero el instalador' }
$dist = Join-Path $Raiz 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$salida = Join-Path $dist 'VoxelWorld-Instalador.exe'
Move-Item $generado $salida -Force
Remove-Item $tmp -Recurse -Force
Write-Output "$salida  ($([math]::Round((Get-Item $salida).Length / 1MB, 1)) MB)"
