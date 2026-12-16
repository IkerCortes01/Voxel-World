# Deja las imagenes de bloques y de items al tamano que usa el juego (256 px de
# lado mayor), guardando la original intacta en Textures/_hd_original/.
#
# PEDIDO: "que regule cuanto espacio tomara VoxelWorld para que no sea para
# nada pesado, y que mejore ... el tiempo de carga".
#
# Es la misma regla que tools/reducir_texturas.py (256 px; "su textura en el
# juego es de 256x256"), pero sin Python: usa el GDI+ que trae Windows. Hacia
# falta porque desde que se corrio el .py se anadieron texturas nuevas de
# 1254x1254 y 1536x1024 que volvieron a entrar enteras en el juego.
#
# MEDIDO (resourcepacks de C:\VoxelWorld, 15-dic): 15 de Blocks (48,1 MB) y
# 26 de Items (62,6 MB) pasaban de 256 px. Cada una cuesta decenas de ms de
# descompresion al arrancar (arranque.log: "paso lento ... Tablones de madera
# de Pino de pseudostrobus.png" 317 ms) y en la grafica se usan a 128 (capa del
# array) o en un icono de 50 px. Ver el informe del parche para el antes/despues.
#
# No toca lo que ya mide 256 o menos, ni Modelos/ (sus texturas se mapean a
# mallas y no se ha medido que se vean igual). Se puede volver a correr:
#
#     powershell -ExecutionPolicy Bypass -File tools\reducir_texturas.ps1
param(
    [string]$Raiz = (Join-Path (Split-Path -Parent $PSScriptRoot) 'resourcepacks\Textures'),
    [int]$Lado = 256,
    [switch]$Simular      # solo lista lo que haria
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Reducir-Carpeta([string]$carpeta) {
    $origen = Join-Path $Raiz $carpeta
    $hd = Join-Path (Join-Path $Raiz '_hd_original') $carpeta
    $hechas = 0; $antesTotal = 0L; $despuesTotal = 0L
    foreach ($f in Get-ChildItem $origen -File | Where-Object { $_.Extension -match '^\.(png|jpe?g)$' }) {
        $bytes = [IO.File]::ReadAllBytes($f.FullName)
        $ms = New-Object IO.MemoryStream(,$bytes)
        try { $im = [Drawing.Image]::FromStream($ms) } catch { $ms.Dispose(); continue }
        $w = $im.Width; $h = $im.Height
        if ([math]::Max($w, $h) -le $Lado) { $im.Dispose(); $ms.Dispose(); continue }
        if ($w -ge $h) { $nw = $Lado; $nh = [math]::Max(1, [int][math]::Round($h * $Lado / $w)) }
        else           { $nh = $Lado; $nw = [math]::Max(1, [int][math]::Round($w * $Lado / $h)) }
        if ($Simular) {
            "{0,-60} {1}x{2} -> {3}x{4}  {5:N0} KB" -f "$carpeta\$($f.Name)", $w, $h, $nw, $nh, ($f.Length / 1KB)
            $im.Dispose(); $ms.Dispose(); continue
        }
        New-Item -ItemType Directory -Force $hd | Out-Null
        $guardada = Join-Path $hd $f.Name
        if (-not (Test-Path -LiteralPath $guardada)) { [IO.File]::WriteAllBytes($guardada, $bytes) }

        $chica = New-Object Drawing.Bitmap($nw, $nh, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $g = [Drawing.Graphics]::FromImage($chica)
        $g.CompositingMode = [Drawing.Drawing2D.CompositingMode]::SourceCopy
        $g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::HighQuality
        # Sin esto GDI+ mezcla el borde con negro transparente y lo oscurece.
        $attr = New-Object Drawing.Imaging.ImageAttributes
        $attr.SetWrapMode([Drawing.Drawing2D.WrapMode]::TileFlipXY)
        $g.DrawImage($im, (New-Object Drawing.Rectangle(0, 0, $nw, $nh)), 0, 0, $w, $h,
                     [Drawing.GraphicsUnit]::Pixel, $attr)
        $g.Dispose(); $attr.Dispose(); $im.Dispose(); $ms.Dispose()

        if ($f.Extension -ieq '.png') {
            $chica.Save($f.FullName, [Drawing.Imaging.ImageFormat]::Png)
        } else {
            $jpg = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
            $p = New-Object Drawing.Imaging.EncoderParameters(1)
            $p.Param[0] = New-Object Drawing.Imaging.EncoderParameter([Drawing.Imaging.Encoder]::Quality, [long]92)
            $chica.Save($f.FullName, $jpg, $p)
        }
        $chica.Dispose()
        $hechas++
        $antesTotal += $bytes.Length
        $despuesTotal += (Get-Item -LiteralPath $f.FullName).Length
    }
    if (-not $Simular) {
        "{0,-7} {1,3} imagenes reducidas: {2:N1} MB -> {3:N1} MB" -f $carpeta, $hechas, ($antesTotal / 1MB), ($despuesTotal / 1MB)
    }
}

Reducir-Carpeta 'Items'
Reducir-Carpeta 'Blocks'
