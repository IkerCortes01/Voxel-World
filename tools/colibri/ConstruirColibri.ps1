# Construye el colibri a partir de AI simulator/23_COLIBRI_ANATOMIA.json:
# piezas sueltas, atlas del motor, mallas OBJ por postura y vistas previas.
# Uso (desde la raiz del proyecto):   powershell -File tools\colibri\ConstruirColibri.ps1
# No necesita compilador de C++: PowerShell compila el C# al vuelo.

$ErrorActionPreference = 'Stop'
$raiz = Resolve-Path (Join-Path $PSScriptRoot '..\..')
Add-Type -Path (Join-Path $PSScriptRoot 'ColibriConstructor.cs') -ReferencedAssemblies System.Drawing, System.Web.Extensions
[ColibriConstructor]::Ejecutar($raiz.Path)
