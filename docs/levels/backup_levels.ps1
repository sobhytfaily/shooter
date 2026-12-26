# Fetches a fresh copy of everybody's levels to this PC, checks that it is whole, and keeps the last 60 and one of every month.
# The secret stays outside the project: first line of the key file. docs/levels/README.md says how to run it every day.
param([string]$Server, [string]$KeyFile = "$env:USERPROFILE\UrbanAssaultLevels\backup.key", [string]$To = "$env:USERPROFILE\UrbanAssaultLevels\copies")
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
if ($Server -notmatch '^https://' -and $Server -notmatch '^http://127\.0\.0\.1:') { throw 'The address has to start with https://' }
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$key = (Get-Content $KeyFile -TotalCount 1).Trim()
New-Item -ItemType Directory -Force $To | Out-Null
$name = Join-Path $To ("levels-{0:yyyyMMdd-HHmmss}.db.gz" -f (Get-Date)); $part = "$name.part"
try {
    Invoke-WebRequest "$($Server.TrimEnd('/'))/v1/backup" -Headers @{ Authorization = "Bearer $key" } -OutFile $part -UseBasicParsing -TimeoutSec 120
    # Whole? It has to unpack to the end and be a database
    $in = New-Object IO.Compression.GZipStream([IO.File]::OpenRead($part), [IO.Compression.CompressionMode]::Decompress)
    try { $out = New-Object IO.MemoryStream; $in.CopyTo($out) } finally { $in.Dispose() }
    if ($out.Length -lt 4096 -or [Text.Encoding]::ASCII.GetString($out.ToArray(), 0, 15) -ne 'SQLite format 3') { throw 'What came is not the database' }
    Move-Item $part $name
} finally { if (Test-Path $part) { Remove-Item $part } }
$all = @(Get-ChildItem $To -Filter 'levels-*.db.gz' | Sort-Object Name -Descending)
$months = @{}; foreach ($f in ($all | Sort-Object Name)) { $m = $f.Name.Substring(7, 6); if (-not $months[$m]) { $months[$m] = $f.Name } }
$all | Select-Object -Skip 60 | Where-Object { $months.Values -notcontains $_.Name } | Remove-Item
"{0}, {1:N0} bytes" -f (Split-Path $name -Leaf), (Get-Item $name).Length
