# Construye los atlas de los dos pecaries a partir de las laminas del usuario
# que estan en "AI simulator/Mamiferos/Pecaris/":
#   Pecari tajacu texture map.webp            -> pecari_collar_atlas.png
#   Pecari de labios blancos texture map.webp -> pecari_labios_blancos_atlas.png
# en resourcepacks/Modelos/Animales/Pecari/, y la tabla de islas que usa el
# juego para mapear la malla: src/fauna/PecariAtlasDatos.h.
# Uso (desde la raiz del proyecto):
#   powershell -ExecutionPolicy Bypass -File tools\pecari\ConstruirPecari.ps1 [-Lado 1024] [-Depurar]
# No necesita nada instalado: PowerShell compila el C# y Windows (WIC) lee el .webp.

param([int]$Lado = 1024, [switch]$Depurar)
$ErrorActionPreference = 'Stop'
$raiz = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Add-Type -AssemblyName PresentationCore, WindowsBase, System.Xaml
$wpf = [System.Windows.Media.Imaging.BitmapSource].Assembly.Location
$wb  = [System.Windows.Point].Assembly.Location
Add-Type -Path (Join-Path $PSScriptRoot 'LaminaPecari.cs') -ReferencedAssemblies $wpf, $wb, 'System.Xaml'

$dirLaminas = Join-Path $raiz 'AI simulator\Mamiferos\Pecaris'
$dirAtlas   = Join-Path $raiz 'resourcepacks\Modelos\Animales\Pecari'
New-Item -ItemType Directory -Force $dirAtlas | Out-Null

# Los nombres llevan acento ("Pecari de labios blancos"): se buscan con comodin
# para no depender de la codificacion de este script.
$especies = @(
    @{ Patron = 'Pecari tajacu*.webp';           Png = 'pecari_collar_atlas.png';         Simbolo = 'ATLAS_PECARI_COLLAR';  Nombre = 'Pecari de collar (Pecari tajacu)' },
    @{ Patron = 'Pecar* de labios blancos*.webp'; Png = 'pecari_labios_blancos_atlas.png'; Simbolo = 'ATLAS_PECARI_LABIOS';  Nombre = 'Pecari de labios blancos (Tayassu pecari)' }
)

$tablas = New-Object System.Text.StringBuilder
foreach ($e in $especies) {
    $lamina = Get-ChildItem $dirLaminas -Filter $e.Patron | Select-Object -First 1
    if (-not $lamina) { throw "No encuentro la lamina $($e.Patron) en $dirLaminas" }
    $png = Join-Path $dirAtlas $e.Png
    $dep = ''
    if ($Depurar) { $dep = Join-Path $dirAtlas ($e.Png -replace '\.png$', '_limpia_depuracion.png') }
    $t0 = Get-Date
    $r = [LaminaPecari]::Construir($lamina.FullName, $png, $dep, $e.Simbolo, $Lado)
    $seg = ((Get-Date) - $t0).TotalSeconds
    "{0}: atlas {1}x{1}, escala {2:0.###}, {3} px de malla repintados, {4:0.0} s -> {5}" -f $e.Nombre, $Lado, $r.Escala, $r.Lineas, $seg, $png
    [void]$tablas.Append([LaminaPecari]::TablaCpp($r, $e.Nombre + ' -- lamina: ' + $lamina.Name)).Append("`n")
}

$cab = @"
// ============================================================================
// ⭐ TABLA DE ISLAS DE LOS ATLAS DEL PECARI -- GENERADA, NO EDITAR A MANO
// ============================================================================
// La escribe tools/pecari/ConstruirPecari.ps1 a partir de las laminas de
// "AI simulator/Mamiferos/Pecaris/". Cada isla: su rectangulo en el atlas
// (u0,v0,u1,v1; v crece hacia ABAJO, como la imagen), su tipo, su centro
// (islas radiales), hasta 12 marcas (ojos, hocico, nuca, collar, glandula,
// grupa) y el perfil de su borde en 64 muestras, todo normalizado a la caja de
// la isla. Lo interpreta src/fauna/PecariTextura.h.
// ============================================================================
#pragma once

namespace Fauna {


"@
$pie = @"
} // namespace Fauna
"@
$texto = $cab + $tablas.ToString() + $pie
$dest = Join-Path $raiz 'src\fauna\PecariAtlasDatos.h'
# LF y UTF-8 sin BOM, como el resto de cabeceras de fauna.
[IO.File]::WriteAllText($dest, ($texto -replace "`r`n", "`n"), (New-Object System.Text.UTF8Encoding $false))
"Tabla -> $dest"
