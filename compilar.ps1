# Compila Resultados.exe para .NET Compact Framework 3.5 (Windows CE) sin Visual Studio 2008:
# descarga el redistribuible oficial de Microsoft, extrae sus ensamblados y compila con csc.exe.
param([string]$Version = "1.0.0")
$ErrorActionPreference = "Stop"
$raiz = $PSScriptRoot
$tmp = if ($env:RUNNER_TEMP) { Join-Path $env:RUNNER_TEMP "netcf" } else { Join-Path $raiz ".netcf" }
New-Item -ItemType Directory -Force $tmp | Out-Null
$msi = Join-Path $tmp "NETCFSetupv35.msi"

if (-not (Test-Path $msi)) {
  # Microsoft ya no lo sirve: se prueba el enlace original y copias de archive.org (se verifica la firma de Microsoft)
  $orig = "download.microsoft.com/download/c/b/e/cbe1c611-7f2f-4bcf-921d-2df718591e1e/NETCFSetupv35.msi"
  $urls = @("https://$orig", "https://web.archive.org/web/2020id_/http://$orig", "https://web.archive.org/web/2015id_/http://$orig", "https://web.archive.org/web/2010id_/http://$orig")
  foreach ($url in $urls) {
    try {
      Write-Host "Descargando $url"
      Invoke-WebRequest $url -OutFile $msi -UseBasicParsing
      $firma = Get-AuthenticodeSignature $msi
      Write-Host "Firma: $($firma.Status) $($firma.SignerCertificate.Subject)"
      if ($firma.Status -eq 'Valid' -and $firma.SignerCertificate.Subject -match 'O=Microsoft Corporation') { break }
      Write-Host "Firma no válida, se descarta"
    } catch { Write-Host "  falló: $_" }
    Remove-Item $msi -ErrorAction SilentlyContinue
  }
  if (-not (Test-Path $msi)) { throw "No se pudo descargar NETCFSetupv35.msi" }
}

$ext = Join-Path $tmp "x"
if (-not (Test-Path $ext)) {
  $p = Start-Process msiexec.exe -ArgumentList "/a `"$msi`" /qn TARGETDIR=`"$ext`"" -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "msiexec terminó con código $($p.ExitCode)" }
}
$mscorlib = Get-ChildItem $ext -Recurse -Filter mscorlib.dll | Where-Object { $_.FullName -match 'WindowsCE' } | Select-Object -First 1
if (-not $mscorlib) {
  # La extracción administrativa no trae los ensamblados: instalación normal
  Write-Host "Instalando NETCFSetupv35.msi..."
  Start-Process msiexec.exe -ArgumentList "/i `"$msi`" /qn /l*v `"$tmp\instalar.log`"" -Wait
  $sdk = @("${env:ProgramFiles(x86)}\Microsoft.NET\SDK\CompactFramework", "$env:ProgramFiles\Microsoft.NET\SDK\CompactFramework") | Where-Object { Test-Path $_ }
  $mscorlib = $sdk | ForEach-Object { Get-ChildItem $_ -Recurse -Filter mscorlib.dll } | Where-Object { $_.FullName -match 'v3\.5.*WindowsCE' } | Select-Object -First 1
  if ($mscorlib) { $ext = $mscorlib.Directory.Parent.FullName }
}
if (-not $mscorlib) {
  Get-ChildItem $ext -Recurse | Select-Object -First 80 FullName | Format-Table -AutoSize | Out-String -Width 300 | Write-Host
  throw "No encuentro mscorlib.dll de Windows CE dentro del MSI"
}
$ref = $mscorlib.DirectoryName
Write-Host "Ensamblados del Compact Framework: $ref"

$csc = Join-Path $env:WINDIR "Microsoft.NET\Framework\v4.0.30319\csc.exe"
$out = Join-Path $raiz "out"
New-Item -ItemType Directory -Force $out | Out-Null
$v4 = ($Version -split '\.') + @("0", "0", "0") | Select-Object -First 4
(Get-Content "$raiz\src\AssemblyInfo.cs") -replace 'AssemblyVersion\("[^"]*"\)', "AssemblyVersion(`"$($v4 -join '.')`")" | Set-Content "$out\AssemblyInfo.cs" -Encoding UTF8
$fuentes = @(Get-ChildItem "$raiz\src\*.cs" | Where-Object Name -ne "AssemblyInfo.cs" | ForEach-Object FullName) + "$out\AssemblyInfo.cs"
& $csc /nologo /noconfig /nostdlib+ /target:winexe /platform:anycpu /optimize+ /codepage:65001 `
  "/out:$out\Resultados.exe" "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Drawing.dll" "/r:$ref\System.Windows.Forms.dll" $fuentes
if ($LASTEXITCODE -ne 0) { throw "Error de compilación" }
Remove-Item "$out\AssemblyInfo.cs"

# Runtime del Compact Framework para el aparato, por si no lo trae instalado
$cab = Get-ChildItem $ext -Recurse -Filter "NETCFv35.wce.armv4i.cab" | Select-Object -First 1
if ($cab) { Copy-Item $cab.FullName "$out\NETCFv35.wce.armv4i.cab" }
Write-Host "Compilado: $out\Resultados.exe"
