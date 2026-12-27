# ReClaw - szybki test wersji PSP w PPSSPP (Windows, PowerShell 5.1+)
#
# 1. Pobiera najnowszy build PSP z GitHub Actions (gałąź claw-experimental,
#    paczka reclaw-psp.zip) - tylko gdy jest nowszy niż ten, który już masz
# 2. Rozpakowuje go na "kartę pamięci" PPSSPP (memstick\PSP\GAME\RECLAW)
#    i dokłada CLAW.REZ z Twoich buildów testowych (albo z folderu, który wskażesz)
# 3. Uruchamia EBOOT.PBP w PPSSPP
# 4. W czasie gry zapisuje logi (reclaw.log, ppsspp.log) na bieżąco do
#    logs\claw-psp\<data_godzina>_<commit>\ i otwiera ten folder po zamknięciu
#    PPSSPP, po jego awarii albo gdy gra stanie (12 s bez wpisu w logu).
#    Po awarii dochodzi awaria.txt: wpisy z Dziennika zdarzeń Windows
#
# Uruchomienie: dwuklik na psp-test.bat
# Opcje:  -Force          pobierz nawet gdy ten build już jest rozpakowany
#         -BezPobierania  uruchom to, co już jest rozpakowane (działa bez internetu)
#         -Filmy          skopiuj też CLAW.FEC (filmy, ok. 370 MB)
#         -NoLogs         nie czekaj na zamknięcie PPSSPP, nie zbieraj logów
#         -Grafika vulkan inna grafika PPSSPP: d3d11 (domyślnie), vulkan albo opengl
#         -Setup          wybierz ponownie PPSSPP i folder z CLAW.REZ (test_psp.json)
#
# Wymaga raz: GitHub CLI (winget install --id GitHub.cli) i gh auth login -
# paczki z GitHub Actions pobiera się tylko po zalogowaniu (jak w main*.bat).

param(
    [switch]$Force,
    [switch]$BezPobierania,
    [switch]$Filmy,
    [switch]$NoLogs,
    [switch]$Setup,
    [ValidateSet('d3d11', 'vulkan', 'opengl')][string]$Grafika = 'd3d11',
    [string]$Galaz = 'claw-experimental',
    [string]$Folder = $(if ((Split-Path $PSScriptRoot -Leaf) -eq 'skrypty') { Split-Path $PSScriptRoot } else { $PSScriptRoot })
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Repo = 'eHerbaciarz/reclaw-engine'
$Paczka = 'reclaw-psp.zip'
$SettingsFile = Join-Path $PSScriptRoot 'test_psp.json'

function Say($text, $color = 'Gray') { Write-Host $text -ForegroundColor $color }

# ------------------------------------------------------------ ustawienia
$settings = [ordered]@{ PpssppExe = ''; RezDir = ''; LastCommit = '' }
if (Test-Path -LiteralPath $SettingsFile) {
    $loaded = Get-Content -LiteralPath $SettingsFile -Raw | ConvertFrom-Json
    foreach ($p in $loaded.PSObject.Properties) { $settings[$p.Name] = $p.Value }
}
function Save-Settings { $settings | ConvertTo-Json | Set-Content -LiteralPath $SettingsFile -Encoding UTF8 }

function Find-Ppsspp {
    foreach ($r in 'D:\Gry\ppsspp_win', 'D:\Gry\Emulatory', 'D:\Gry', "$env:ProgramFiles\PPSSPP", "$env:USERPROFILE\Downloads", "$env:USERPROFILE\Desktop") {
        if (-not (Test-Path -LiteralPath $r)) { continue }
        $hit = Get-ChildItem -LiteralPath $r -Filter 'PPSSPPWindows*.exe' -Recurse -Depth 2 -ErrorAction SilentlyContinue |
               Sort-Object { $_.Name -notmatch '64' } | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return ''
}
if ($Setup -or -not $settings.PpssppExe -or -not (Test-Path -LiteralPath $settings.PpssppExe)) {
    Say 'Szukam PPSSPP...'
    $found = Find-Ppsspp
    if ($found) { Say "PPSSPP: $found" }
    if (-not $found -or $Setup) {
        Add-Type -AssemblyName System.Windows.Forms
        $dlg = New-Object System.Windows.Forms.OpenFileDialog
        $dlg.Title = 'Wskaż PPSSPPWindows64.exe'
        $dlg.Filter = 'PPSSPP (*.exe)|*.exe'
        if ($found) { $dlg.InitialDirectory = Split-Path $found; $dlg.FileName = Split-Path $found -Leaf }
        if ($dlg.ShowDialog() -eq 'OK') { $found = $dlg.FileName }
        elseif (-not $found) { Say 'Nie wybrano PPSSPP.' Red; exit 1 }
    }
    $settings.PpssppExe = $found
    Save-Settings
}

# Prawdziwy CLAW.REZ: spis treści leży wewnątrz pliku (CrazyHook ma atrapę 168 B)
function Test-Rez([string]$path) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { return $false }
    $f = [IO.File]::OpenRead($path)
    try {
        if ($f.Length -lt 139) { return $false }
        [void]$f.Seek(131, 'Begin')
        $b = New-Object byte[] 8
        [void]$f.Read($b, 0, 8)
        $offset = [long][BitConverter]::ToUInt32($b, 0); $size = [long][BitConverter]::ToUInt32($b, 4)
        return ($size -gt 0 -and $offset + $size -le $f.Length)
    } finally { $f.Dispose() }
}
function Find-Rez {
    $dirs = @()
    if ($settings.RezDir) { $dirs += $settings.RezDir }
    foreach ($b in 'experimental', 'main', 'main-test', 'nobox-newphysics') { $dirs += Join-Path $Folder "builds\reclaw-windows-$b\data" }
    $dirs += Join-Path $Folder 'builds\crazyhook-windows'
    $dirs += $Folder
    foreach ($d in $dirs) {
        foreach ($s in '', 'pl', 'en') {
            $p = $(if ($s) { Join-Path (Join-Path $d $s) 'CLAW.REZ' } else { Join-Path $d 'CLAW.REZ' })
            if (Test-Rez $p) { return $p }
        }
    }
    return ''
}

$ppsspp = $settings.PpssppExe
$ppssppDir = Split-Path $ppsspp

# "Karta pamięci": memstick obok programu, a w wersji z instalatora
# (installed.txt) folder zapisany w tym pliku albo Dokumenty\PPSSPP
$memstick = Join-Path $ppssppDir 'memstick'
$installed = Join-Path $ppssppDir 'installed.txt'
if (Test-Path -LiteralPath $installed) {
    $memstick = [string](Get-Content -LiteralPath $installed -Encoding UTF8 | Select-Object -First 1)
    if (-not $memstick) { $memstick = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'PPSSPP' }
}
$gameDir = Join-Path $memstick 'PSP\GAME\RECLAW'
$eboot = Join-Path $gameDir 'EBOOT.PBP'

# Otwarty PPSSPP: nie zamykamy go na siłę (może w nim trwać inna gra)
while (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $ppsspp }) {
    Say 'PPSSPP jest otwarty - zamknij go.' Yellow
    Read-Host 'Potem naciśnij Enter' | Out-Null
}

# ------------------------------------------------------------ pobieranie
# (przez .NET: ">" w PowerShell 5.1 psuje pliki binarne, a komunikat gh na stderr przerywa skrypt)
function Invoke-Gh([string]$arguments, [string]$outFile = '') {
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo.FileName = (Get-Command gh -CommandType Application | Select-Object -First 1).Source
    $p.StartInfo.Arguments = $arguments
    $p.StartInfo.UseShellExecute = $false
    $p.StartInfo.RedirectStandardOutput = $true
    $p.StartInfo.RedirectStandardError = $true
    [void]$p.Start()
    $err = $p.StandardError.ReadToEndAsync()
    $out = $(if ($outFile) { [IO.File]::Create($outFile) } else { New-Object IO.MemoryStream })
    try {
        $p.StandardOutput.BaseStream.CopyTo($out)
        $p.WaitForExit()
        if ($p.ExitCode -ne 0) { throw "gh: $($err.Result.Trim())" }
        if (-not $outFile) { return [Text.Encoding]::UTF8.GetString($out.ToArray()) }
    } finally { $out.Dispose(); $p.Dispose() }
}

$haveBuild = Test-Path -LiteralPath $eboot
if ($BezPobierania) {
    if (-not $haveBuild) { Say "Nie ma jeszcze buildu w $gameDir - uruchom raz bez -BezPobierania." Red; exit 1 }
} else {
    Say "Szukam najnowszego buildu PSP ($Galaz)..."
    if (-not (Get-Command gh -CommandType Application -ErrorAction SilentlyContinue)) {
        Say 'Brak GitHub CLI. Zainstaluj: winget install --id GitHub.cli, potem: gh auth login' Red; exit 1
    }
    $loggedIn = $true
    try { [void](Invoke-Gh 'auth status') } catch { $loggedIn = $false }
    if (-not $loggedIn) {
        Say 'Nie jesteś zalogowany w GitHub CLI - logowanie (jednorazowo).' Yellow
        cmd /c 'gh auth login --hostname github.com --git-protocol https --web'
        if ($LASTEXITCODE -ne 0) { Say 'Logowanie do GitHuba nie powiodło się.' Red; exit 1 }
    }
    $run = $null; $art = $null
    try {
        $runs = @((Invoke-Gh "api `"repos/$Repo/actions/workflows/ports.yml/runs?branch=$Galaz&per_page=15`"" | ConvertFrom-Json).workflow_runs)
        $wToku = $runs | Where-Object { $_.status -ne 'completed' } | Select-Object -First 1
        if ($wToku) { Say "Uwaga: nowszy build $($wToku.head_sha.Substring(0,7)) jeszcze się robi - biorę ostatni gotowy." Yellow }
        foreach ($r in ($runs | Where-Object { $_.status -eq 'completed' })) {
            $all = @((Invoke-Gh "api `"repos/$Repo/actions/runs/$($r.id)/artifacts?per_page=100`"" | ConvertFrom-Json).artifacts)
            $art = $all | Where-Object { $_.name -eq $Paczka -and -not $_.expired } | Select-Object -First 1
            if ($art) { $run = $r; break }
        }
        if (-not $art) { throw "nie znalazłem paczki $Paczka w ostatnich buildach" }
    } catch {
        if (-not $haveBuild) { Say "Nie mogę sprawdzić buildu: $($_.Exception.Message)" Red; exit 1 }
        Say "Nie mogę sprawdzić buildu ($($_.Exception.Message)) - uruchamiam ten, który już jest." Yellow
    }
    if ($art) {
        $commit = [string]$run.head_sha
        Say "Najnowszy build: commit $($commit.Substring(0,7))  (https://github.com/$Repo/commit/$commit)" Cyan
        if ($Force -or $settings.LastCommit -ne $commit -or -not $haveBuild) {
            $tmp = Join-Path ([IO.Path]::GetTempPath()) 'reclaw-psp-test'
            if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
            New-Item -ItemType Directory -Force -Path $tmp | Out-Null
            $zip = Join-Path $tmp 'paczka.zip'; $unz = Join-Path $tmp 'x'
            Say "Pobieram $Paczka ($([math]::Round($art.size_in_bytes / 1MB, 1)) MB)..."
            Invoke-Gh "api repos/$Repo/actions/artifacts/$($art.id)/zip" $zip
            $digest = $(if ($art.PSObject.Properties['digest']) { [string]$art.digest } else { '' })
            if ($digest -and ('sha256:' + (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash) -ne $digest) {
                Say 'Pobrany plik jest uszkodzony (zła suma kontrolna) - spróbuj jeszcze raz.' Red; exit 1
            }
            Expand-Archive -LiteralPath $zip -DestinationPath $unz
            # GitHub czasem pakuje reclaw-psp.zip jeszcze raz w swój zip
            $inner = Join-Path $unz $Paczka
            if (Test-Path -LiteralPath $inner) { Expand-Archive -LiteralPath $inner -DestinationPath $unz -Force }
            $src = Join-Path $unz 'PSP\GAME\RECLAW'
            if (-not (Test-Path -LiteralPath (Join-Path $src 'EBOOT.PBP'))) { Say 'W paczce nie ma PSP\GAME\RECLAW\EBOOT.PBP.' Red; exit 1 }
            New-Item -ItemType Directory -Force -Path $gameDir | Out-Null
            # pliki gry nadpisane; data\ (CLAW.REZ) i save\ (zapisy) zostają
            Get-ChildItem -LiteralPath $src -Force | Copy-Item -Destination $gameDir -Recurse -Force
            Remove-Item -LiteralPath $tmp -Recurse -Force
            $settings.LastCommit = $commit
            Save-Settings
            Say "Rozpakowane do: $gameDir" Green
        } else { Say 'Ten build jest już rozpakowany (pobierz ponownie: -Force).' Green }
    }
}
$commit = [string]$settings.LastCommit
$short = $(if ($commit.Length -ge 7) { $commit.Substring(0, 7) } else { 'nieznany' })

# ------------------------------------------------------------ dane gry
$rezDst = Join-Path $gameDir 'data\CLAW.REZ'
New-Item -ItemType Directory -Force -Path (Split-Path $rezDst) | Out-Null
$rez = Find-Rez
if ($Setup -or (-not $rez -and -not (Test-Rez $rezDst))) {
    $answer = Read-Host "Folder z prawdziwym CLAW.REZ (ok. 100 MB) [$(if ($rez) { Split-Path $rez })]"
    if ($answer) { $settings.RezDir = $answer.Trim('"'); $rez = Find-Rez }
    Save-Settings
}
if ($rez -and (-not (Test-Rez $rezDst) -or (Get-Item -LiteralPath $rez).Length -ne (Get-Item -LiteralPath $rezDst).Length)) {
    Say "Kopiuję CLAW.REZ z $(Split-Path $rez)..."
    Copy-Item -LiteralPath $rez -Destination $rezDst -Force
}
if (-not (Test-Rez $rezDst)) { Say "Uwaga: brak CLAW.REZ w $(Split-Path $rezDst) - gra pokaże tylko komunikat. Ustaw folder: -Setup" Yellow }
if ($Filmy) {
    $fecDst = Join-Path $gameDir 'data\CLAW.FEC'
    $fec = @((Join-Path $Folder 'CLAW.fec')) + $(if ($rez) { Join-Path (Split-Path $rez) 'CLAW.FEC' }) |
           Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
    if (-not $fec) { Say 'Nie znalazłem CLAW.FEC - gra bez filmów.' Yellow }
    elseif (-not (Test-Path -LiteralPath $fecDst) -or (Get-Item -LiteralPath $fec).Length -ne (Get-Item -LiteralPath $fecDst).Length) {
        Say 'Kopiuję CLAW.FEC (filmy)...'
        Copy-Item -LiteralPath $fec -Destination $fecDst -Force
    }
}

# ------------------------------------------------------------ uruchomienie
# Folder na logi powstaje PRZED startem, a PPSSPP pisze log prosto do niego:
# nic nie ginie, nawet gdy gra się wysypie albo okno skryptu zostanie zamknięte.
$started = Get-Date
$logDir = Join-Path $Folder "logs\claw-psp\$($started.ToString('yyyy-MM-dd_HH-mm-ss'))_$short"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$ppLog = Join-Path $logDir 'ppsspp.log'
$gameLog = Join-Path $gameDir 'save\reclaw.log'
Set-Content -LiteralPath (Join-Path $logDir 'commit.txt') -Value $commit

# Log gry skopiowany do folderu logów (gra go właśnie zapisuje, więc czytany bez blokady)
function Copy-GameLog {
    if (-not (Test-Path -LiteralPath $gameLog)) { return $false }
    if ((Get-Item -LiteralPath $gameLog).LastWriteTime -lt $started) { return $false }
    try {
        $in = New-Object IO.FileStream($gameLog, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]'ReadWrite, Delete'))
        try {
            $out = [IO.File]::Create((Join-Path $logDir 'reclaw.log'))
            try { $in.CopyTo($out) } finally { $out.Dispose() }
        } finally { $in.Dispose() }
        return $true
    } catch { return $false }
}

# Przebieg testu krok po kroku: widać, co się stało, nawet gdy skrypt nie dojdzie do końca
$journal = Join-Path $logDir 'przebieg.txt'
function Note($text) {
    try { Add-Content -LiteralPath $journal -Value "$(Get-Date -Format 'HH:mm:ss') $text" -Encoding UTF8 } catch { }
}
$script:opened = $false
function Open-Logs {
    if ($script:opened) { return }
    $script:opened = $true
    Note 'otwieram folder z logami'
    try { Start-Process explorer.exe -ArgumentList ('"' + $logDir + '"') } catch { Note "explorer: $_" }
}
# Windows zapisuje awarie programów (moduł, kod błędu) i sterownika grafiki w Dzienniku zdarzeń
function Save-CrashEvents {
    try {
        $ev = @()
        $ev += Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1001, 1002; StartTime = $started } -ErrorAction SilentlyContinue |
               Where-Object { $_.Message -match 'PPSSPP' }
        $ev += Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = $started } -ErrorAction SilentlyContinue |
               Where-Object { $_.ProviderName -match 'Display|nvlddmkm|amdkmdag|amdwddmg|igfx' }
        $ev = @($ev | Where-Object { $_ })
        if ($ev.Count) {
            $ev | Sort-Object TimeCreated | ForEach-Object { "$($_.TimeCreated)  $($_.ProviderName)  $($_.Id)`r`n$($_.Message)`r`n" } |
                Set-Content -LiteralPath (Join-Path $logDir 'awaria.txt') -Encoding UTF8
        }
        Note "zdarzenia Windows o awarii: $($ev.Count)"
        return $ev.Count
    } catch { Note "Dziennik zdarzeń: $_"; return 0 }
}

$backend = @{ d3d11 = 'directx11'; vulkan = 'vulkan'; opengl = 'gles' }[$Grafika]
Say "Uruchamiam PPSSPP ($Grafika): $eboot"
$proc = Start-Process -FilePath $ppsspp -WorkingDirectory $ppssppDir -PassThru `
        -ArgumentList @(('"--log=' + $ppLog + '"'), "--graphics=$backend", ('"' + $eboot + '"'))
$null = $proc.Handle   # bez tego Windows PowerShell nie poda kodu wyjścia
Note "start: PPSSPP pid $($proc.Id), grafika $Grafika, build $short"
if ($NoLogs) { exit 0 }

Say "Logi na bieżąco: $logDir"
Say 'Graj. Folder z logami otworzę po zamknięciu albo awarii PPSSPP. Nie zamykaj tego okna.'
# Działająca gra pisze do reclaw.log co ok. 5 s (wczytanie poziomu: do 8 s), więc cisza = awaria, zawieszenie albo pauza.
$cisza = 12
$copied = $false
$logTime = $null
$lastChange = Get-Date
$quiet = $false
try {
    while (-not $proc.HasExited) {
        Start-Sleep -Seconds 1
        if (Test-Path -LiteralPath $gameLog) {
            $t = (Get-Item -LiteralPath $gameLog).LastWriteTime
            if ($t -ge $started -and $t -ne $logTime) {
                $logTime = $t
                $lastChange = Get-Date
                if ($quiet) { $quiet = $false; Note 'gra znów pisze do logu' }
                if (Copy-GameLog) { $copied = $true }
            }
        }
        # Okienko "program przestał działać": PPSSPP padł, choć proces jeszcze jest
        if (-not $script:opened -and (Get-Process -Name WerFault -ErrorAction SilentlyContinue)) {
            Note 'działa WerFault (Windows obsługuje awarię programu)'
            if ((Save-CrashEvents) -gt 0) {
                Say 'PPSSPP się wysypał. Otwieram folder z logami.' Yellow
                Open-Logs
            }
        }
        if (-not $quiet -and ((Get-Date) - $lastChange).TotalSeconds -ge $cisza) {
            $quiet = $true
            $proc.Refresh()
            $state = $(if ($proc.HasExited) { 'PPSSPP już nie działa' } elseif ($proc.Responding) { 'okno PPSSPP odpowiada' } else { 'okno PPSSPP NIE odpowiada' })
            Note "cisza w logu gry od $cisza s, $state"
            $null = Save-CrashEvents
            Say "Gra od $cisza s nic nie zapisuje: wysypała się, wisi albo stoi na pauzie ($state)." Yellow
            Say 'Jeśli PPSSPP pokazuje ekran błędu, zrób jego zrzut i dołóż do logów.' Yellow
            Open-Logs
        }
    }
    $proc.WaitForExit()
    $code = $proc.ExitCode
    Note "PPSSPP zamknięty, kod wyjścia $code"
    if ($code) {
        Say ('PPSSPP zakończył się błędem (kod 0x{0:X8}).' -f $code) Yellow
        Start-Sleep -Seconds 3   # Windows dopisuje zdarzenie chwilę po awarii
        $null = Save-CrashEvents
    }
} catch {
    Note "błąd skryptu: $_ ($($_.InvocationInfo.ScriptLineNumber))"
    Say "Błąd skryptu: $_" Red
} finally {
    # ---------------------------------------------------- logi (także po Ctrl+C)
    if (Copy-GameLog) { $copied = $true }
    if (-not $copied) { Say 'Gra nie zapisała nowego reclaw.log - zobacz ppsspp.log.' Yellow }
    $pop = Join-Path $gameDir 'save\reclaw_previous.log'
    if (Test-Path -LiteralPath $pop) { Copy-Item -LiteralPath $pop -Destination $logDir -Force -ErrorAction SilentlyContinue }
    if (-not (Test-Path -LiteralPath $ppLog)) { Say 'PPSSPP nie zapisał swojego logu (ppsspp.log).' Yellow }
    Say "Logi: $logDir" Green
    Open-Logs
    Note 'koniec'
}
