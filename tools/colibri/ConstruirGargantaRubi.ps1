# Construye el atlas del colibri garganta rubi (Archilochus colubris) desde la
# lamina del usuario: AI simulator/Mamiferos/Colibris/Colibrí garganta rubí Texture map.webp
# Salida: resourcepacks/Modelos/Animales/ColibriGargantaRubi/garganta_rubi_atlas_{macho,hembra}.png,
#         garganta_rubi_atlas.json y AI simulator/Mamiferos/Colibris/ColibriGargantaRubiAtlas.h
# Uso (desde la raiz del proyecto):   powershell -File tools\colibri\ConstruirGargantaRubi.ps1 [carpetaDepuracion]
# No instala nada: WIC (PresentationCore) lee el webp y PowerShell compila el C#.
# Despues, las mallas: tools\colibri\exportar_garganta_rubi.cpp (ver su cabecera).
param([string]$Depuracion = '')
$ErrorActionPreference = 'Stop'
$raiz = Resolve-Path (Join-Path $PSScriptRoot '..\..')
Add-Type -Path (Join-Path $PSScriptRoot 'AtlasGargantaRubi.cs') -ReferencedAssemblies PresentationCore, WindowsBase, System.Xaml
[AtlasGargantaRubi]::Ejecutar($raiz.Path, $Depuracion)
