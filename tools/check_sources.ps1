# Checks the encoding rules of the sources (run by GitHub Actions; can also be run by hand).
#   src\*.cpp, src\*.inl, tests\*.cpp : UTF-8 with exactly one BOM, CRLF line endings
#   ClientManager.default.ini         : UTF-16 LE with BOM (required by the Windows INI API)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$latin1 = [Text.Encoding]::GetEncoding(28591)   # one byte = one char
$bom = [string][char]0xEF + [char]0xBB + [char]0xBF
$bad = @()

$files = Get-ChildItem (Join-Path $root 'src\*'), (Join-Path $root 'tests\*') -Include *.cpp, *.inl -File
if (-not $files) { throw 'No source files found.' }
foreach ($f in $files) {
    $s = $latin1.GetString([IO.File]::ReadAllBytes($f.FullName))
    if (-not $s.StartsWith($bom, [StringComparison]::Ordinal)) { $bad += "$($f.Name): no UTF-8 BOM" }
    elseif ($s.IndexOf($bom, 3, [StringComparison]::Ordinal) -ge 0) { $bad += "$($f.Name): more than one BOM" }
    if ($s -match '(?<!\r)\n') { $bad += "$($f.Name): LF line ending without CR" }
}

$ini = [IO.File]::ReadAllBytes((Join-Path $root 'ClientManager.default.ini'))
if ($ini.Length -lt 2 -or $ini[0] -ne 0xFF -or $ini[1] -ne 0xFE) { $bad += 'ClientManager.default.ini: not UTF-16 LE with BOM' }

if ($bad) {
    $bad | ForEach-Object { Write-Host $_ }
    exit 1
}
Write-Host "Encoding check passed ($($files.Count) source files and the default ini)."
