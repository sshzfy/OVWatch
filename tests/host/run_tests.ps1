$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$repo = Split-Path -Parent $root
$gcc = (Get-Command gcc.exe -ErrorAction Stop).Source
$source = Join-Path $PSScriptRoot 'test_lcd.c'
$include = Join-Path $repo 'BSP\Inc'
$exe = Join-Path $PSScriptRoot 'test_lcd.exe'

& $gcc -std=c99 -Wall -Wextra -Werror -I $include $source -o $exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $exe
exit $LASTEXITCODE