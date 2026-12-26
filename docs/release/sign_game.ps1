# The last step after packaging and before the Steam upload, for Windows' Smart App Control. Run it for every release, also without a certificate.
#
#   .\docs\release\sign_game.ps1                                repairs Shooter.exe; signs nothing
#   .\docs\release\sign_game.ps1 -Subject "Name on it"          and signs with a certificate in Windows' own store: USB token, Certum, SSL.com's cloud key adapter
#   .\docs\release\sign_game.ps1 -Dlib <dll> -Metadata <json>   and signs with Microsoft Artifact Signing (its signtool plug-in and the account's metadata file)
#   .\docs\release\sign_game.ps1 -Check                         changes nothing, tells what is signed and what is not
#
# Why the repair: Epic ships the small starter signed. Packaging puts our icon in and cuts the signature off, but the file's header still points
# to it. Windows sees a broken signature, and signtool refuses the file (0x800700C1). It also still says "BootstrapPackagedGame, Epic Games".
#
# No password, key or account name belongs in this file or in git: the token or the cloud service asks for its own sign-in.
param([string]$Folder = (Join-Path $PSScriptRoot '..\..\Windows'), [string]$Subject, [string]$Dlib, [string]$Metadata, [string]$Pfx,
      [string]$Timestamp = 'http://timestamp.digicert.com', [switch]$Check)
$ErrorActionPreference = 'Stop'
$Folder = (Resolve-Path $Folder).Path
function Get-Unsigned { @(Get-ChildItem $Folder -Recurse -File -Include *.exe, *.dll | Where-Object { (Get-AuthenticodeSignature $_.FullName).Status -ne 'Valid' }) }
function Show-Unsigned($list) { $list | ForEach-Object { '  ' + $_.FullName.Substring($Folder.Length + 1) } }

if ($Check) {
    $left = Get-Unsigned
    if ($left.Count) { "Without a valid signature: $($left.Count)"; Show-Unsigned $left; exit 1 }
    'Every program and library is signed.'; exit 0
}

Add-Type -TypeDefinition @'
using System; using System.IO; using System.ComponentModel; using System.Runtime.InteropServices;
public static class Starter
{
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr LoadLibraryEx(string f, IntPtr z, uint flags);
    [DllImport("kernel32", SetLastError = true)] static extern bool FreeLibrary(IntPtr m);
    [DllImport("kernel32", SetLastError = true)] static extern IntPtr FindResourceEx(IntPtr m, IntPtr type, IntPtr name, ushort lang);
    [DllImport("kernel32")] static extern IntPtr LoadResource(IntPtr m, IntPtr r);
    [DllImport("kernel32")] static extern IntPtr LockResource(IntPtr r);
    [DllImport("kernel32")] static extern uint SizeofResource(IntPtr m, IntPtr r);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr BeginUpdateResource(string f, bool drop);
    [DllImport("kernel32", SetLastError = true)] static extern bool UpdateResource(IntPtr h, IntPtr type, IntPtr name, ushort lang, byte[] data, uint n);
    [DllImport("kernel32", SetLastError = true)] static extern bool EndUpdateResource(IntPtr h, bool discard);
    [DllImport("imagehlp", CharSet = CharSet.Unicode)] static extern uint MapFileAndCheckSumW(string f, out uint header, out uint sum);
    const ushort English = 0x409;

    // The name, company and version Windows shows for a program
    public static void CopyName(string from, string to)
    {
        IntPtr m = LoadLibraryEx(from, IntPtr.Zero, 0x22); if (m == IntPtr.Zero) throw new Win32Exception();
        IntPtr r = FindResourceEx(m, (IntPtr)16, (IntPtr)1, English); if (r == IntPtr.Zero) throw new Win32Exception();
        byte[] data = new byte[SizeofResource(m, r)]; Marshal.Copy(LockResource(LoadResource(m, r)), data, 0, data.Length); FreeLibrary(m);
        IntPtr h = BeginUpdateResource(to, false); if (h == IntPtr.Zero) throw new Win32Exception();
        if (!UpdateResource(h, (IntPtr)16, (IntPtr)1, English, data, (uint)data.Length)) throw new Win32Exception();
        if (!EndUpdateResource(h, false)) throw new Win32Exception();
    }

    // Forgets a signature that lies behind the end of the file. A signature that is really there stays
    public static bool DropLostSignature(string file)
    {
        byte[] b = File.ReadAllBytes(file); int pe = BitConverter.ToInt32(b, 0x3c), opt = pe + 24, slot = opt + 112 + 8 * 4;
        if (BitConverter.ToUInt16(b, opt) != 0x20b) throw new Exception("not a 64-bit program: " + file);
        uint at = BitConverter.ToUInt32(b, slot), n = BitConverter.ToUInt32(b, slot + 4);
        if (n == 0 || (long)at + n <= b.LongLength) return false;
        Array.Clear(b, slot, 8); File.WriteAllBytes(file, b);
        uint was, sum; if (MapFileAndCheckSumW(file, out was, out sum) != 0) throw new Exception("checksum: " + file);
        BitConverter.GetBytes(sum).CopyTo(b, opt + 64); File.WriteAllBytes(file, b); return true;
    }
}
'@
$game = Join-Path $Folder 'Shooter\Binaries\Win64\Shooter-Win64-Shipping.exe'; $starter = Join-Path $Folder 'Shooter.exe'
if ((Get-AuthenticodeSignature $starter).Status -ne 'Valid') {
    [Starter]::CopyName($game, $starter)
    $lost = [Starter]::DropLostSignature($starter)
    $v = (Get-Item $starter).VersionInfo; "Shooter.exe: $($v.ProductName), $($v.CompanyName)$(if ($lost) { '; the lost signature is out of its header' })"
}

$who = if ($Dlib -and $Metadata) { @('/dlib', $Dlib, '/dmdf', $Metadata) } elseif ($Subject) { @('/n', $Subject) } elseif ($Pfx) { @('/f', $Pfx) }
$left = Get-Unsigned
if (-not $who) { "NOT SIGNED, no certificate given: $($left.Count)"; Show-Unsigned $left; exit 0 }
$tool = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin' -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
    Where-Object FullName -like '*\x64\*' | Sort-Object FullName | Select-Object -Last 1
if (-not $tool) { 'signtool.exe is missing: install the Windows SDK.'; exit 2 }
foreach ($file in $left) {
    & $tool.FullName sign /fd SHA256 /tr $Timestamp /td SHA256 /d 'Urban Assault' @who $file.FullName
    if ($LASTEXITCODE -ne 0) { "NOT signed: $($file.Name)"; exit 3 }
}
$left = Get-Unsigned
if ($left.Count) { 'Signed, but Windows does not trust the certificate:'; $left | ForEach-Object { "  $($_.Name): $((Get-AuthenticodeSignature $_.FullName).StatusMessage)" }; exit 4 }
'All signed and trusted. Ready for Steam.'
