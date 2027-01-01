# Windows build helper. Use only on the PSP MPG pack, before distribution.
# The pause menu's fallback picture is too large to decode on a fragmented 32 MB PSP.
# Keep the original PL/EN files for the title screen. Split only the pause screen.
param([Parameter(Mandatory)][string]$Source, [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Read-EntryBytes($zip, $name) {
    $stream = $zip.GetEntry($name).Open()
    $buf = [IO.MemoryStream]::new()
    try { $stream.CopyTo($buf); return ,$buf.ToArray() }
    finally { $stream.Dispose(); $buf.Dispose() }
}

function Write-EntryBytes($zip, $name, [byte[]]$bytes) {
    $entry = $zip.GetEntry($name)
    if ($entry) { $entry.Delete() }
    $stream = $zip.CreateEntry($name).Open()
    try { $stream.Write($bytes, 0, $bytes.Length) }
    finally { $stream.Dispose() }
}

function Update-Controls($assets) {
    $text = [Text.Encoding]::UTF8.GetString((Read-EntryBytes $assets 'INGAME_MENU.XML'))
    $items = [regex]::Matches($text, '(?s)<MenuItem>\s*<Name>CONTROLS_IMAGE</Name>.*?</MenuItem>')
    if ($items.Count -ne 2) { throw 'Unexpected PSP controls menu layout' }
    foreach ($m in $items) {
        if ($m.Value -notmatch '<Position x="20" y="(\d+)"' -or
            !$m.Value.Contains('controls_{platform}_{lang}.png')) { throw 'Unexpected diagram' }
        $y = $Matches[1]
        $parts = foreach ($i in 0..4) {
            $x = 20 + 120*$i
            '<MenuItem><Name>PAD_STRIP_' + $i + '</Name><Type>Text</Type><State>Disabled</State>' +
            '<DisabledImage>/CONTROLS/pad_' + $i + '_{lang}.png</DisabledImage>' +
            '<Position x="' + $x + '" y="' + $y + '" /></MenuItem>'
        }
        $text = $text.Replace($m.Value, ($parts -join [Environment]::NewLine))
    }
    Write-EntryBytes $assets 'INGAME_MENU.XML' ([Text.Encoding]::UTF8.GetBytes($text))
    foreach ($lang in 'pl','en') {
        $bytes = Read-EntryBytes $assets "CONTROLS/controls_playstation_$lang.png"
        $inputStream = [IO.MemoryStream]::new($bytes)
        $bitmap = [Drawing.Bitmap]::new($inputStream)
        try {
            if ($bitmap.Width -ne 600 -or $bitmap.Height -ne 240) { throw 'Unexpected diagram size' }
            foreach ($i in 0..4) {
                $rect = [Drawing.Rectangle]::new((120*$i),0,120,240)
                $tile = $bitmap.Clone($rect, $bitmap.PixelFormat)
                $buffer = [IO.MemoryStream]::new()
                try {
                    $tile.Save($buffer, [Drawing.Imaging.ImageFormat]::Png)
                    Write-EntryBytes $assets ("CONTROLS/pad_{0}_{1}.png" -f $i,$lang) $buffer.ToArray()
                } finally { $tile.Dispose(); $buffer.Dispose() }
            }
        } finally { $bitmap.Dispose(); $inputStream.Dispose() }
    }
}

$src = (Resolve-Path -LiteralPath $Source).Path
$out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
$temp = $out + '.' + [guid]::NewGuid().ToString('N') + '.tmp'
$path = 'PSP/GAME/RECLAW/ASSETS.ZIP'
[IO.File]::Copy($src, $temp, $false)
try {
    $port = [IO.Compression.ZipFile]::Open($temp, 'Update')
    try {
        $raw = Read-EntryBytes $port $path
        $data = [IO.MemoryStream]::new()
        try {
            $data.Write($raw, 0, $raw.Length)
            $data.Position = 0
            $assets = [IO.Compression.ZipArchive]::new($data, 'Update', $true)
            try { Update-Controls $assets } finally { $assets.Dispose() }
            Write-EntryBytes $port $path $data.ToArray()
        } finally { $data.Dispose() }
    } finally { $port.Dispose() }
    [IO.File]::Move($temp, $out)
} finally {
    if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
}
