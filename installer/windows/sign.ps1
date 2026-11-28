# Signs a Windows binary with an Authenticode certificate when one is configured.
# The certificate and password come from the environment so no secret is stored
# in the repository:
#   TORTOR_SIGN_PFX            path to the .pfx/.p12 certificate (enables signing)
#   TORTOR_SIGN_PASSWORD       certificate password (optional)
#   TORTOR_SIGN_TOOL           path to signtool.exe (auto-detected if unset)
#   TORTOR_SIGN_TIMESTAMP_URL  RFC3161 timestamp server (DigiCert by default)
param([Parameter(Mandatory = $true)][string]$Path)

$ErrorActionPreference = "Stop"

$pfx = $env:TORTOR_SIGN_PFX
if ([string]::IsNullOrWhiteSpace($pfx)) {
    Write-Output "Signing skipped for $Path (TORTOR_SIGN_PFX is not set)."
    return
}
if (-not (Test-Path -LiteralPath $Path)) { throw "File to sign not found: $Path" }
if (-not (Test-Path -LiteralPath $pfx)) { throw "Certificate not found: $pfx" }

$signtool = $env:TORTOR_SIGN_TOOL
if ([string]::IsNullOrWhiteSpace($signtool)) {
    $kits = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin"
    $signtool = Get-ChildItem -LiteralPath $kits -Filter signtool.exe -Recurse `
        -ErrorAction SilentlyContinue | Sort-Object FullName |
        Select-Object -Last 1 -ExpandProperty FullName
    if (-not $signtool) { throw "signtool.exe not found; set TORTOR_SIGN_TOOL." }
}
if (-not (Test-Path -LiteralPath $signtool)) { throw "signtool.exe not found: $signtool" }

$timestamp = $env:TORTOR_SIGN_TIMESTAMP_URL
if ([string]::IsNullOrWhiteSpace($timestamp)) { $timestamp = "http://timestamp.digicert.com" }

$signArgs = @("sign", "/f", $pfx, "/fd", "SHA256")
$password = $env:TORTOR_SIGN_PASSWORD
if (-not [string]::IsNullOrEmpty($password)) { $signArgs += @("/p", $password) }
$signArgs += @("/tr", $timestamp, "/td", "SHA256", $Path)

& $signtool @signArgs
if ($LASTEXITCODE -ne 0) { throw "Signing failed for $Path" }
& $signtool verify /pa $Path
if ($LASTEXITCODE -ne 0) { throw "Signature verification failed for $Path" }
Write-Output "Signed: $Path"
