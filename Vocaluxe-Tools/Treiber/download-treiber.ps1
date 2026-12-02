# Laedt die Microsoft-Installer in diesen Ordner (einmalig, ca. 250 MB).
$d = $PSScriptRoot
$files = @{
  'vcredist2010_x64.exe'         = 'https://download.microsoft.com/download/1/6/5/165255E7-1014-4D0A-B094-B6A430A6BFFC/vcredist_x64.exe'
  'vc_redist2015-2022_x64.exe'   = 'https://aka.ms/vs/17/release/vc_redist.x64.exe'
  'directx_Jun2010_redist.exe'   = 'https://download.microsoft.com/download/8/4/A/84A35BF1-DAFE-4AE8-82AF-AD2AE20B6B14/directx_Jun2010_redist.exe'
  'ndp48-x86-x64-allos-enu.exe'  = 'https://go.microsoft.com/fwlink/?linkid=2088631'
}
foreach ($f in $files.Keys) {
  $p = Join-Path $d $f
  if (Test-Path $p) { Write-Host "vorhanden: $f"; continue }
  Write-Host "Lade $f ..."
  Invoke-WebRequest $files[$f] -OutFile $p -UseBasicParsing
  $s = Get-AuthenticodeSignature $p
  if ($s.Status -ne 'Valid' -or $s.SignerCertificate.Subject -notmatch 'Microsoft') { Remove-Item $p; Write-Error "Signatur ungueltig: $f" }
}
Write-Host 'Fertig.'
