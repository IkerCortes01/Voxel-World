# Saca el sonido de un video y lo guarda en mp3, con los codecs de Windows
# (Media Foundation): no hace falta instalar nada.
#
#   powershell -File tools\mp4_a_mp3.ps1 -Entrada video.mp4 -Salida sonido.mp3
#
# PEDIDO: "anade este sonido al horno cuando esta cocinando [...] y conviertelo
# en mp3".
param(
    [Parameter(Mandatory = $true)][string]$Entrada,
    [Parameter(Mandatory = $true)][string]$Salida
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
$null = [Windows.Media.Transcoding.MediaTranscoder, Windows.Media.Transcoding, ContentType = WindowsRuntime]
$null = [Windows.Media.MediaProperties.MediaEncodingProfile, Windows.Media.MediaProperties, ContentType = WindowsRuntime]

$metodos = [System.WindowsRuntimeSystemExtensions].GetMethods()
$asTaskOp = ($metodos | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
$asTaskAccProg = ($metodos | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncActionWithProgress`1' })[0]
function Esperar($op, [Type]$tipo) {
    $t = $asTaskOp.MakeGenericMethod($tipo).Invoke($null, @($op))
    $t.Wait() | Out-Null
    return $t.Result
}

$Entrada = (Resolve-Path -LiteralPath $Entrada).Path
$dir = Split-Path -Parent $Salida
if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
$dir = (Resolve-Path -LiteralPath $dir).Path
$nombre = Split-Path -Leaf $Salida

$origen = Esperar ([Windows.Storage.StorageFile]::GetFileFromPathAsync($Entrada)) ([Windows.Storage.StorageFile])
$carpeta = Esperar ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync($dir)) ([Windows.Storage.StorageFolder])
$destino = Esperar ($carpeta.CreateFileAsync($nombre, [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])

$perfil = [Windows.Media.MediaProperties.MediaEncodingProfile]::CreateMp3([Windows.Media.MediaProperties.AudioEncodingQuality]::High)
$trans = New-Object Windows.Media.Transcoding.MediaTranscoder
$prep = Esperar ($trans.PrepareFileTranscodeAsync($origen, $destino, $perfil)) ([Windows.Media.Transcoding.PrepareTranscodeResult])
if (-not $prep.CanTranscode) { Write-Output ("NO SE PUEDE: " + $prep.FailureReason); exit 1 }
$t = $asTaskAccProg.MakeGenericMethod([double]).Invoke($null, @($prep.TranscodeAsync()))
$t.Wait() | Out-Null
Write-Output ("hecho: " + (Join-Path $dir $nombre) + "  " + (Get-Item -LiteralPath (Join-Path $dir $nombre)).Length + " bytes")
