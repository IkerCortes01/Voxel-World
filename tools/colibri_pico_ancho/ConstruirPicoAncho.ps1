# Construye el colibri pico ancho norteno (Cynanthus latirostris) a partir de
# "AI simulator/63_COLIBRI_PICO_ANCHO_ANATOMIA.json" y de la lamina .webp del
# macho: atlas del macho y de la hembra, mascara de iridiscencia, mallas OBJ por
# postura, nido y vistas previas en resourcepacks/Modelos/Animales/ColibriPicoAncho/.
# Uso (desde la raiz del proyecto):  powershell -File tools\colibri_pico_ancho\ConstruirPicoAncho.ps1
# No necesita compilador de C++ ni nada instalado: PowerShell compila el C# y
# Windows (WIC) lee el .webp.

$ErrorActionPreference = 'Stop'
$raiz = Resolve-Path (Join-Path $PSScriptRoot '..\..')
Add-Type -AssemblyName PresentationCore, WindowsBase, System.Xaml
$wpf = [System.Windows.Media.Imaging.BitmapSource].Assembly.Location
$wb  = [System.Windows.Point].Assembly.Location
Add-Type -Path (Join-Path $PSScriptRoot 'Limpieza.cs'), (Join-Path $PSScriptRoot 'PicoAnchoConstructor.cs') `
    -ReferencedAssemblies $wpf, $wb, 'System.Xaml', 'System.Web.Extensions'
[PicoAnchoConstructor]::Ejecutar($raiz.Path)
