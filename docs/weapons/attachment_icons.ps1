# Cuts the sheet that attachment_icons.html draws into one picture for each attachment, trimmed to what is on it: attachment_icons.ps1 sheet.png
param([Parameter(Mandatory)][string]$Sheet)
$ErrorActionPreference = 'Stop'; Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot '..\..\Art\AttachmentIcons'; New-Item -ItemType Directory -Force $out | Out-Null
$text = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'attachments.js')); $items = ($text.Substring($text.IndexOf('module.exports =') + 16) | ConvertFrom-Json).items
$all = [Drawing.Bitmap]::FromFile((Resolve-Path $Sheet)); $n = 0; $made = 0
foreach ($name in $items.PSObject.Properties.Name) {
    $cx = ($n % 8) * 256; $cy = [math]::Floor($n / 8) * 128; $n++; $l = 256; $r = -1; $t = 128; $b = -1
    for ($y = 0; $y -lt 128; $y++) { for ($x = 0; $x -lt 256; $x++) { if ($all.GetPixel($cx + $x, $cy + $y).A -gt 8) { if ($x -lt $l) { $l = $x }; if ($x -gt $r) { $r = $x }; if ($y -lt $t) { $t = $y }; if ($y -gt $b) { $b = $y } } } }
    if ($r -lt 0) { continue }   # iron sights that are part of the gun
    # one clear pixel round it, and sizes the compression likes
    $l = [math]::Max(0, $l - 1); $t = [math]::Max(0, $t - 1); $w = [math]::Ceiling(($r + 2 - $l) / 4) * 4; $h = [math]::Ceiling(($b + 2 - $t) / 4) * 4
    $pic = New-Object Drawing.Bitmap $w, $h, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    for ($y = 0; $y -lt $h; $y++) { for ($x = 0; $x -lt $w; $x++) { $a = if ($l + $x -lt 256 -and $t + $y -lt 128) { $all.GetPixel($cx + $l + $x, $cy + $t + $y).A } else { 0 }; $pic.SetPixel($x, $y, [Drawing.Color]::FromArgb($a, 255, 255, 255)) } }
    $pic.Save((Join-Path $out "T_Attach_$name.png")); $pic.Dispose(); $made++
}
"$made pictures"
