# Creates the files to attach to a GitHub Release, signed for the built-in updater.
#   First run : creates the signing key and writes src\update_key.h  (then rebuild with build.bat)
#   Later runs: writes release\vX.Y.Z\ with the zip (exe, README.txt, default ini) and update.txt
#   With a zip : signs the zip built by GitHub Actions (drag it onto make_release.bat) instead of packing a local build
param(
    [Parameter(Position = 0)][string]$FromZip = "",
    [string]$Key = "",
    [SecureString]$Password,
    [switch]$SkipVersionCheck
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Key) {
    $base = if ($env:USERPROFILE) { $env:USERPROFILE } else { $env:HOME }
    $Key = Join-Path (Join-Path $base 'ClientManager-signing') 'update_private.key'
}
$header = Join-Path (Join-Path $root 'src') 'update_key.h'
$ascii = [Text.Encoding]::ASCII
$curve = [Security.Cryptography.ECCurve+NamedCurves]::nistP256
$sha256 = [Security.Cryptography.HashAlgorithmName]::SHA256

function Get-Plain([SecureString]$s) {
    $p = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($s)
    try { [Runtime.InteropServices.Marshal]::PtrToStringBSTR($p) }
    finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($p) }
}
function Get-Keys([string]$pw, [byte[]]$salt) {
    $kdf = New-Object Security.Cryptography.Rfc2898DeriveBytes($pw, $salt, 200000, $sha256)
    , $kdf.GetBytes(64)
}
function Get-Hex([byte[]]$b) { -join ($b | ForEach-Object { $_.ToString('x2') }) }
function Get-Mac([byte[]]$k, [byte[]]$salt, [byte[]]$iv, [byte[]]$data) {
    $h = New-Object Security.Cryptography.HMACSHA256 (, [byte[]]$k[32..63])
    , $h.ComputeHash([byte[]]($salt + $iv + $data))
}
function Write-Header([string]$hex) {
    $text = "// Public key for verifying update manifests (ECDSA P-256, X||Y in hex).`r`n" +
            "// tools\make_release.bat writes this file the first time it creates the signing key.`r`n" +
            "#define UPDATE_PUBLIC_KEY `"$hex`"`r`n"
    [IO.File]::WriteAllText($header, $text, $ascii)
}

if ($FromZip -and -not (Test-Path -LiteralPath $FromZip)) { throw "Zip not found: $FromZip" }
if (-not (Test-Path $Key)) {
    # A zip from CI already contains a public key, so a new private key could never match it.
    if ($FromZip) { throw "Signing key not found: $Key" }
    Write-Host "No signing key found. Creating a new one:"
    Write-Host "  $Key"
    if (-not $Password) {
        $Password = Read-Host 'Choose a password for the key (8+ characters)' -AsSecureString
        $again = Read-Host 'Type it again' -AsSecureString
        if ((Get-Plain $Password) -cne (Get-Plain $again)) { throw 'The passwords do not match.' }
    }
    if ((Get-Plain $Password).Length -lt 8) { throw 'The password is too short.' }
    $ec = [Security.Cryptography.ECDsa]::Create($curve)
    $p = $ec.ExportParameters($true)
    $plain = [byte[]]($p.D + $p.Q.X + $p.Q.Y)
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    $salt = New-Object byte[] 16; $rng.GetBytes($salt)
    $iv = New-Object byte[] 16; $rng.GetBytes($iv)
    $k = Get-Keys (Get-Plain $Password) $salt
    $aes = [Security.Cryptography.Aes]::Create()
    $enc = $aes.CreateEncryptor([byte[]]$k[0..31], $iv).TransformFinalBlock($plain, 0, $plain.Length)
    $mac = Get-Mac $k $salt $iv $enc
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Key) | Out-Null
    [IO.File]::WriteAllLines($Key, [string[]]@(
        [Convert]::ToBase64String($salt), [Convert]::ToBase64String($iv),
        [Convert]::ToBase64String($enc), [Convert]::ToBase64String($mac)))
    Write-Header (Get-Hex ([byte[]]($p.Q.X + $p.Q.Y)))
    Write-Host ""
    Write-Host "Done. BACK UP the key file and remember the password."
    Write-Host "Now run build.bat, then run this script again."
    exit 0
}

# ---- load the key ----
if (-not $Password) { $Password = Read-Host 'Signing key password' -AsSecureString }
$lines = [IO.File]::ReadAllLines($Key)
$salt = [Convert]::FromBase64String($lines[0])
$iv = [Convert]::FromBase64String($lines[1])
$enc = [Convert]::FromBase64String($lines[2])
$k = Get-Keys (Get-Plain $Password) $salt
if ((Get-Hex (Get-Mac $k $salt $iv $enc)) -ne (Get-Hex ([Convert]::FromBase64String($lines[3])))) {
    throw 'Wrong password, or the key file is damaged.'
}
$aes = [Security.Cryptography.Aes]::Create()
$plain = $aes.CreateDecryptor([byte[]]$k[0..31], $iv).TransformFinalBlock($enc, 0, $enc.Length)
$par = New-Object Security.Cryptography.ECParameters
$par.Curve = $curve
$par.D = [byte[]]$plain[0..31]
$q = New-Object Security.Cryptography.ECPoint
$q.X = [byte[]]$plain[32..63]
$q.Y = [byte[]]$plain[64..95]
$par.Q = $q
$ec = [Security.Cryptography.ECDsa]::Create()
$ec.ImportParameters($par)
$pubHex = Get-Hex ([byte[]]($q.X + $q.Y))

# ---- checks ----
if (-not ([IO.File]::ReadAllText($header).Contains($pubHex))) {
    Write-Header $pubHex
    Write-Host "src\update_key.h did not match the key and has been rewritten. Run build.bat, then run this again."
    exit 1
}
$names = @('ClientManager.exe', 'README.txt', 'ClientManager.default.ini')
if ($FromZip) {
    $zipBytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $FromZip).ProviderPath)
    Add-Type -AssemblyName System.IO.Compression
    $archive = New-Object IO.Compression.ZipArchive (New-Object IO.MemoryStream (, $zipBytes))
    $got = ($archive.Entries | ForEach-Object { $_.FullName } | Sort-Object) -join ', '
    $want = ($names | Sort-Object) -join ', '
    if ($got -cne $want) { throw "Unexpected files in the zip: $got" }
    $exe = Join-Path ([IO.Path]::GetTempPath()) ("ClientManager_" + [Guid]::NewGuid().ToString('N') + '.exe')
    $from = $archive.GetEntry('ClientManager.exe').Open()
    $to = [IO.File]::Create($exe)
    try { $from.CopyTo($to) } finally { $to.Dispose(); $from.Dispose() }
} else {
    $exe = Join-Path $root 'ClientManager.exe'
    if (-not (Test-Path $exe)) { throw 'ClientManager.exe not found. Run build.bat first.' }
}
if (-not $ascii.GetString([IO.File]::ReadAllBytes($exe)).Contains($pubHex)) {
    throw 'ClientManager.exe was built without this public key.'
}
$vh = [IO.File]::ReadAllText((Join-Path (Join-Path $root 'src') 'version.h'))
$ver = (@('MAJOR', 'MINOR', 'PATCH') | ForEach-Object {
    if ($vh -notmatch "#define\s+APP_VERSION_$_\s+(\d+)") { throw "APP_VERSION_$_ not found in version.h" }
    $Matches[1]
}) -join '.'
if (-not $SkipVersionCheck) {
    $fv = (Get-Item $exe).VersionInfo.FileVersion
    if (-not ($fv -and $fv.StartsWith($ver))) { throw "ClientManager.exe is version '$fv' but version.h says $ver." }
}
if ($FromZip) { Remove-Item -LiteralPath $exe }

# ---- output ----
$out = Join-Path (Join-Path $root 'release') "v$ver"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force -Path $out | Out-Null
$zipName = "ClientManager_v$ver.zip"
$zip = Join-Path $out $zipName
# The CI zip is copied byte for byte: the manifest must match the file already attached to the release.
if ($FromZip) { [IO.File]::WriteAllBytes($zip, $zipBytes) }
else { Compress-Archive -Path ($names | ForEach-Object { Join-Path $root $_ }) -DestinationPath $zip }
$bytes = [IO.File]::ReadAllBytes($zip)
$sha = [Security.Cryptography.SHA256]::Create()
$manifest = "ClientManager-Update 2`nversion=$ver`nzip=$zipName|$($bytes.Length)|$(Get-Hex ($sha.ComputeHash($bytes)))`n"
$sig = $ec.SignData($ascii.GetBytes($manifest), $sha256)
[IO.File]::WriteAllText((Join-Path $out 'update.txt'), $manifest + "sig=$(Get-Hex $sig)`n", $ascii)

Write-Host ""
if ($FromZip) {
    Write-Host "Upload update.txt to the draft release (the zip is already there), then publish it:"
    Write-Host "  $(Join-Path $out 'update.txt')"
    Write-Host "SHA-256 of the signed zip (must match the one shown on the release page):"
    Write-Host "  $(Get-Hex ($sha.ComputeHash($bytes)))"
} else {
    Write-Host "Attach the two files in this folder to the GitHub Release (tag v$ver):"
    Write-Host "  $out"
}
