# Fails unless every DLL that every executable and DLL in an unpacked package imports is
# either in the package (beside nec-workbench.exe, or beside the file that imports it) or a
# Windows system DLL. The Visual C++ runtime never counts as a system DLL, even on a machine
# that has it installed, so a package that would need the redistributable fails here.
# The files named with -WindowsOnly (the bundled engines, solvers/nec2c.exe and
# solvers/onec.exe) must be there and import Windows system DLLs only, none from the package.
# Prints each file's imports and the package's DLLs.
# Usage: check-imports.ps1 -Package <folder> -Compiler <cl.exe CMake used> [-WindowsOnly <file>,...]
param([Parameter(Mandatory)] [string] $Package, [Parameter(Mandatory)] [string] $Compiler,
    [string[]] $WindowsOnly = @())
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot PeImports.psm1)

$dumpbin = Get-Dumpbin $Compiler
$root = (Resolve-Path $Package).Path
$missing = @()
$report = @()
foreach ($file in Get-ChildItem $root -Recurse -File -Include *.exe, *.dll | Sort-Object FullName) {
    $relative = $file.FullName.Substring($root.Length + 1)
    $shipped = @()
    foreach ($name in Get-PeImports $dumpbin $file.FullName) {
        if ((Test-Path (Join-Path $root $name)) -or (Test-Path (Join-Path $file.DirectoryName $name))) {
            $shipped += $name
        } elseif (-not (Test-WindowsSystemDll $name)) {
            $missing += "$relative imports $name"
        }
    }
    $report += "$relative -> $(if ($shipped) { $shipped -join ', ' } else { 'Windows only' })"
    if ($shipped -and ($WindowsOnly | Where-Object { ($_ -replace '/', '\') -ieq $relative })) {
        $missing += "$relative must import Windows DLLs only, but imports $($shipped -join ', ') from the package"
    }
}
foreach ($required in $WindowsOnly) {
    if (-not (Test-Path (Join-Path $root $required) -PathType Leaf)) { $missing += "$required is not in the package" }
}
$dlls = Get-ChildItem $root -Recurse -File -Filter *.dll | ForEach-Object { $_.FullName.Substring($root.Length + 1) } |
    Sort-Object
$report += "DLLs in the package ($($dlls.Count)): $($dlls -join ', ')"
$report
if ($missing) {
    $missing | ForEach-Object { Write-Output "MISSING: $_" }
    Write-Output "$($missing.Count) import problems: DLLs neither in the package nor Windows system DLLs, or a bundled engine missing or importing package DLLs"
    exit 1
}
exit 0
