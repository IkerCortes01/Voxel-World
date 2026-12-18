# Construye el colibri berilo (Saucerottia beryllina) a partir de
# AI simulator/Mamiferos/Colibris/53_COLIBRI_BERILO_ANATOMIA.json: limpia el mapa de texturas
# (fondo, rejilla y rotulos fuera), arma los atlas del motor (macho y hembra),
# la mascara de iridiscencia, las mallas OBJ por postura, el borron de alas,
# el nido y las vistas previas.
# Uso (desde la raiz del proyecto):   powershell -File tools\colibri_berilo\ConstruirBerilo.ps1
# No necesita compilador de C++ ni nada instalado: PowerShell compila el C#
# al vuelo y el .webp se lee con WIC (el codec WebP viene con Windows 10/11).

$ErrorActionPreference = 'Stop'
$raiz = Resolve-Path (Join-Path $PSScriptRoot '..\..')
Add-Type -AssemblyName PresentationCore, WindowsBase

# El .webp de referencia -> PNG temporal (System.Drawing no lee webp).
$json = Get-Content (Join-Path $raiz 'AI simulator\Mamiferos\Colibris\53_COLIBRI_BERILO_ANATOMIA.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$fuente = Join-Path $raiz ($json.modelo_3d.atlas_fuente -replace '/', '\')
$tmp = Join-Path ([IO.Path]::GetTempPath()) 'berilo_fuente.png'
$fs = [IO.File]::OpenRead($fuente)
try {
    $dec = [Windows.Media.Imaging.BitmapDecoder]::Create($fs, 'PreservePixelFormat', 'OnLoad')
    $enc = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $enc.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($dec.Frames[0]))
    $o = [IO.File]::Create($tmp); $enc.Save($o); $o.Close()
} finally { $fs.Close() }

Add-Type -Path (Join-Path $PSScriptRoot 'BeriloConstructor.cs') -ReferencedAssemblies System.Drawing, System.Web.Extensions
[BeriloConstructor]::Ejecutar($raiz.Path, $tmp)
