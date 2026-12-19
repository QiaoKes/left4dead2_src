#requires -Version 7.0
<#
.SYNOPSIS
Checks local DLL and linker PDB identities without loading game modules or querying symbol servers.
.EXAMPLE
pwsh -File scripts/check-perf-symbols.ps1 -Directory build/profiles/debug/windows/x64/debug -Modules engine,client,shaderapidx11
.EXAMPLE
./scripts/check-perf-symbols.ps1 -Directory build/profiles/diagnostics/windows/x64/release -Modules engine.dll,client.dll -Csv build/perf/symbols.csv
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][Alias('Dir')][string]$Directory,
    [Alias('Module')][string[]]$Modules = @('engine', 'client', 'server', 'materialsystem'),
    [string]$Csv
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (!$IsWindows) { throw 'This check requires Windows DbgHelp.' }
$root = Get-Item -LiteralPath $Directory
if (!$root.PSIsContainer -or $root.PSProvider.Name -ne 'FileSystem') { throw "Expected a local directory: $Directory" }
if ($Csv -and [IO.Path]::GetExtension($Csv) -ne '.csv') { throw 'The report path must end in .csv.' }

# Accept both a PowerShell string array and a comma-separated argument from pwsh -File.
$names = @(foreach ($item in $Modules -split ',') {
    $name = $item.Trim() -replace '\.dll$', ''
    if ($name -notmatch '^[a-zA-Z0-9_-][a-zA-Z0-9_.-]*$') { throw "Invalid module name: '$item'" }
    $name
})
if (!$names.Count) { throw 'Specify at least one module.' }

if (!('PerfSymbolIndex' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PerfSymbolIndex {
    // SYMSRV_INDEX_INFOW from DbgHelp.h. The native strings include a trailing NUL.
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    public struct Index {
        public uint Size;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=261)] public string File;
        public int Stripped;
        public uint Timestamp, ImageSize;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=261)] public string DbgFile;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=261)] public string PdbFile;
        public Guid Guid;
        public uint Signature, Age;
    }
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    [DllImport("dbghelp.dll", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    static extern bool SymSrvGetFileIndexInfoW(string path, ref Index index, uint flags);
    public static Index Read(string path) {
        Index index = new Index();
        index.Size = (uint)Marshal.SizeOf(typeof(Index));
        if (!SymSrvGetFileIndexInfoW(path, ref index, 0))
            throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        return index;
    }
}
'@
}

$rows = @(foreach ($name in $names | Sort-Object -Unique) {
    $row = [ordered]@{
        Module = $name
        Directory = $root.FullName
        DllGuid = $null
        DllAge = $null
        PdbGuid = $null
        PdbAge = $null
        Matched = $false
        Error = ''
    }
    foreach ($kind in 'Dll', 'Pdb') {
        $path = Join-Path $root.FullName "$name.$($kind.ToLowerInvariant())"
        try {
            if (![IO.File]::Exists($path)) { throw 'File missing or inaccessible' }
            $index = [PerfSymbolIndex]::Read($path)
            $row["${kind}Guid"] = $index.Guid
            $row["${kind}Age"] = $index.Age
            if ($index.Guid -eq [Guid]::Empty) { throw 'Missing CodeView GUID' }
        } catch {
            $row.Error += "$([IO.Path]::GetFileName($path)): $($_.Exception.GetBaseException().Message) "
        }
    }
    if (!$row.Error) {
        $row.Matched = $row.DllGuid -eq $row.PdbGuid -and $row.DllAge -eq $row.PdbAge
        if (!$row.Matched) { $row.Error = 'DLL and PDB GUID or age mismatch' }
    }
    [pscustomobject]$row
})
if ($Csv) {
    $rows | Export-Csv -LiteralPath $Csv -Encoding utf8
} else {
    $rows
}
$failures = @($rows | Where-Object { !$_.Matched } | ForEach-Object { "$($_.Module): $($_.Error)" })
if ($failures.Count) { throw ($failures -join [Environment]::NewLine) }
