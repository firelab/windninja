$ErrorActionPreference = 'Stop'
$bin = "$env:RUNNER_TEMP\WindNinja\bin"
$env:PATH = "$bin;$env:SystemRoot\System32;$env:SystemRoot"
$curl = Get-ChildItem "$bin\*curl*.dll"
if ($curl.Count -ne 1) { throw "Expected one installed curl DLL" }
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class InstalledCurl {
    [DllImport(@"$($curl.FullName)", CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr curl_version();
}
"@
$version = [Runtime.InteropServices.Marshal]::PtrToStringAnsi([InstalledCurl]::curl_version())
Write-Host $version
if ($version -notmatch 'Schannel') { throw 'Expected Schannel for Windows TLS trust' }
