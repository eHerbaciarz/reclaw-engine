# ReClaw dla Windows z wybranej gałęzi: pobranie, dane gry, uruchomienie
# (samo albo obok oryginalnego Pazura - do nagrań porównawczych).
#
#  1. Pobiera najnowszą paczkę ReClaw dla Windows (-Paczka: zwykła z Box2D albo
#     reclaw-windows-nobox-x86_64 bez Box2D) z gałęzi -Galaz z GitHuba
#     (tylko gdy jest nowsza niż ta, którą już masz) do
#     builds\reclaw-windows-<Nazwa> (zapisy i ustawienia w save\ zostają;
#     stary folder builds\reclaw-windows\<Nazwa> jest przenoszony).
#  2. Raz kopiuje do niej zapis z builds\save, potem raz ustawia zapis na 100 %
#     (wszystkie poziomy i punkty kontrolne na każdym poziomie trudności, gra
#     ukończona, wszyscy bossowie; ponownie: usuń save\.zapis-100).
#  3. Podpina dane gry z oryginału (builds\crazyhook-windows: CLAW.REZ albo Assets).
#  4. -Porownanie: uruchamia oryginał (plik .exe w builds\crazyhook-windows) i ReClaw w trybie
#     lustra (okno 4:3, powtarza klawisze z okna oryginału), obok siebie.
#     Bez -Porownanie: uruchamia tylko ReClaw.
#
# Wymaga raz: GitHub CLI (winget install --id GitHub.cli) i zalogowania
# (gh auth login) - paczki z GitHub Actions pobiera się tylko po zalogowaniu.
#
# Uruchamiaj przez main*.bat / Comparision-*.bat albo:
#   powershell -ExecutionPolicy Bypass -File reclaw-windows.ps1 -Galaz claw-main -Nazwa main [-Paczka reclaw-windows-nobox-x86_64] [-Porownanie] [-BezPobierania] [-Fizyka tiles5]
#
# -Fizyka tiles: nowa fizyka na kafelkach (docs/FIZYKA_KAFELKI.md) bez zmiany
# config.xml, plus nagrywanie przycisków do save\rec_*.txt (dla testera).

param(
    [string]$Folder = $(if ((Split-Path $PSScriptRoot -Leaf) -eq 'skrypty') { Split-Path $PSScriptRoot } else { $PSScriptRoot }),   # folder z batami i builds\
    [string]$Repo = "eHerbaciarz/reclaw-engine",
    [string]$Galaz = "claw-experimental",
    [string]$Nazwa = "experimental",
    [string]$Paczka = "reclaw-windows-x86_64",
    [switch]$Porownanie,
    [switch]$BezPobierania,
    [string]$Fizyka = ""
)

$ErrorActionPreference = "Stop"
# Oryginal: builds\crazyhook-windows (dawniej: orginal\)
$Oryginal = Join-Path $Folder "builds\crazyhook-windows"
if (-not (Test-Path $Oryginal) -and (Test-Path (Join-Path $Folder "orginal"))) { $Oryginal = Join-Path $Folder "orginal" }
# Program oryginalu: CLAW.EXE / Claw.exe, albo inny .exe z "claw" lub "crazy" w nazwie
$OryginalExe = $null
if (Test-Path $Oryginal) {
    $exes = Get-ChildItem $Oryginal -Filter *.exe -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch 'unins|setup|config' }
    $OryginalExe = ($exes | Where-Object { $_.Name -ieq 'CLAW.EXE' } | Select-Object -First 1)
    if (-not $OryginalExe) { $OryginalExe = $exes | Where-Object { $_.Name -match '(?i)claw|crazy' } | Select-Object -First 1 }
    if (-not $OryginalExe -and @($exes).Count -eq 1) { $OryginalExe = $exes | Select-Object -First 1 }
}
$ReClawDir = Join-Path $Folder "builds\reclaw-windows-$Nazwa"
# dawny uklad: builds\reclaw-windows\<Nazwa> - przeniesiony raz (z zapisami)
$StaryDir = Join-Path $Folder "builds\reclaw-windows\$Nazwa"
if ((Test-Path $StaryDir) -and -not (Test-Path $ReClawDir)) {
    Get-Process ReClaw -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($StaryDir, [StringComparison]::OrdinalIgnoreCase) } |
        Stop-Process -Force
    Start-Sleep -Milliseconds 500
    Move-Item $StaryDir $ReClawDir
    Write-Host "Przeniesiono $StaryDir -> $ReClawDir"
    $staryRodzic = Join-Path $Folder "builds\reclaw-windows"
    if (-not (Get-ChildItem $staryRodzic -Force -ErrorAction SilentlyContinue)) { Remove-Item $staryRodzic -Force }
}
$SaveSrc = Join-Path $Folder "builds\save"
$Tmp = Join-Path $env:TEMP "reclaw-pobieranie-$Nazwa"

function Krok($tekst) { Write-Host ""; Write-Host "== $tekst" -ForegroundColor Cyan }

if ($Porownanie -and -not $OryginalExe) {
    throw "Nie znalazlem programu oryginalu (.exe) w $Oryginal."
}
# ReClaw z tego folderu (inne buildy moga dzialac dalej)
function Zamknij-TenReClaw {
    Get-Process ReClaw -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($ReClawDir, [StringComparison]::OrdinalIgnoreCase) } |
        Stop-Process -Force
}

# --- 1. Pobranie --------------------------------------------------------------
if (-not $BezPobierania) {
    Krok "Szukam najnowszej paczki ReClaw ($Galaz)"
    if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
        throw "Brak GitHub CLI. Zainstaluj: winget install --id GitHub.cli, potem: gh auth login"
    }
    # pierwsze uruchomienie: logowanie do GitHuba (otworzy przegladarke)
    # przez cmd: w PowerShell 5 komunikat gh na stderr przerwalby skrypt
    cmd /c "gh auth status >nul 2>&1"
    if ($LASTEXITCODE -ne 0) {
        Write-Host "Nie jestes zalogowany w GitHub CLI - logowanie (jednorazowo)." -ForegroundColor Yellow
        cmd /c "gh auth login --hostname github.com --git-protocol https --web"
        if ($LASTEXITCODE -ne 0) { throw "Logowanie do GitHuba nie powiodlo sie." }
    }
    # przebiegi buildu tej galezi (od najnowszego); paczka z pierwszego, ktory ja ma
    # (lista wszystkich artefaktow repo konczyla sie na 50 - bez starszych galezi)
    $json = cmd /c "gh api `"repos/$Repo/actions/workflows/ports.yml/runs?branch=$Galaz&per_page=15`" 2>nul"
    if ($LASTEXITCODE -ne 0) { throw "gh api nie zadzialalo - czy jestes zalogowany (gh auth login)?" }
    $runs = @(($json | ConvertFrom-Json).workflow_runs | Where-Object { $_.status -eq "completed" })
    # nowszy build jeszcze trwa (albo czeka w kolejce): paczka bedzie dopiero po nim
    $wToku = @(($json | ConvertFrom-Json).workflow_runs | Where-Object { $_.status -ne "completed" })
    if ($wToku.Count -gt 0) {
        $w = $wToku[0]
        Write-Host ""
        Write-Host "Uwaga: nowszy build $($w.head_sha.Substring(0,7)) ($($w.created_at)) jeszcze sie buduje (zwykle 15-25 min)." -ForegroundColor Yellow
        Write-Host "Ostatnia GOTOWA paczka nie ma jeszcze najnowszych zmian." -ForegroundColor Yellow
        # C = czekaj na nowy build (domyslnie po 20 s), U = uruchom od razu ostatnia gotowa
        cmd /c "choice /c CU /t 20 /d C /m `"[C] czekaj na nowy build, [U] uruchom ostatnia gotowa paczke`""
        if ($LASTEXITCODE -eq 1) {
            $start = Get-Date
            while ($true) {
                Start-Sleep -Seconds 30
                $rj = cmd /c "gh api `"repos/$Repo/actions/runs/$($w.id)`" 2>nul"
                if ($LASTEXITCODE -ne 0) { continue }
                $r = $rj | ConvertFrom-Json
                $min = [int]((Get-Date) - $start).TotalMinutes
                if ($r.status -eq "completed") {
                    Write-Host "Build $($w.head_sha.Substring(0,7)) skonczony ($($r.conclusion)) po $min min." -ForegroundColor Green
                    break
                }
                Write-Host "  ...wciaz sie buduje ($($r.status), czekam $min min; Ctrl+C przerywa)"
            }
            $json = cmd /c "gh api `"repos/$Repo/actions/workflows/ports.yml/runs?branch=$Galaz&per_page=15`" 2>nul"
            if ($LASTEXITCODE -ne 0) { throw "gh api nie zadzialalo - czy jestes zalogowany (gh auth login)?" }
            $runs = @(($json | ConvertFrom-Json).workflow_runs | Where-Object { $_.status -eq "completed" })
        } else {
            Write-Host "Biore ostatnia gotowa paczke." -ForegroundColor Yellow
        }
    }
    $art = $null; $bezPaczki = @()
    foreach ($run in $runs) {
        $aj = cmd /c "gh api `"repos/$Repo/actions/runs/$($run.id)/artifacts?per_page=50`" 2>nul"
        if ($LASTEXITCODE -ne 0) { continue }
        $art = ($aj | ConvertFrom-Json).artifacts |
            Where-Object { $_.name -eq $Paczka -and -not $_.expired } | Select-Object -First 1
        if ($art) { break }
        $bezPaczki += "$($run.head_sha.Substring(0,7)) ($($run.created_at), $($run.conclusion))"
    }
    if ($art -and $bezPaczki.Count -gt 0) {
        Write-Host "Nowsze buildy $Galaz bez paczki Windows (nie zbudowala sie): $($bezPaczki -join ', ')" -ForegroundColor Yellow
        Write-Host "Biore starsza paczke." -ForegroundColor Yellow
    }
    if (-not $art) {
        if ($runs.Count -eq 0) { throw "Galaz $Galaz nie ma jeszcze zadnego buildu w GitHub Actions." }
        throw "Zaden build galezi $Galaz nie ma paczki Windows - Windows sie nie zbudowal: $($bezPaczki -join ', ')"
    }

    $znacznik = Join-Path $ReClawDir "wersja.txt"
    $obecna = if (Test-Path $znacznik) { (Get-Content $znacznik -Raw).Trim() } else { "" }
    $nowa = "$($art.id) $($art.workflow_run.head_sha.Substring(0,7)) $($art.created_at)"
    if ($obecna -eq $nowa) {
        Write-Host "Masz juz ostatnia gotowa paczke ($nowa)."
    } else {
        Krok "Pobieram paczke $nowa"
        if (Test-Path $Tmp) { Remove-Item $Tmp -Recurse -Force }
        New-Item -ItemType Directory $Tmp | Out-Null
        $zip = Join-Path $Tmp "artifact.zip"
        # binarne dane: przekierowanie przez cmd (PowerShell 5 psuje bajty przy ">")
        cmd /c "gh api repos/$Repo/actions/artifacts/$($art.id)/zip > `"$zip`""
        if (-not (Test-Path $zip) -or (Get-Item $zip).Length -lt 1000000) { throw "Pobieranie nie powiodlo sie." }

        Krok "Rozpakowuje"
        # do osobnego podfolderu (bez artifact.zip); dwa uklady paczki:
        #  - od 21.12.2026: pliki gry od razu w artefakcie,
        #  - starszy: w artefakcie $Paczka.zip z folderem $Paczka
        $rozp = Join-Path $Tmp "paczka"
        Expand-Archive $zip -DestinationPath $rozp -Force
        $wewn = Get-ChildItem $rozp -Filter "$Paczka.zip" -Recurse | Select-Object -First 1
        if ($wewn) { Expand-Archive $wewn.FullName -DestinationPath $rozp -Force }
        $exe = Get-ChildItem $rozp -Filter "ReClaw.exe" -File -Recurse | Select-Object -First 1
        if (-not $exe) { throw "W paczce nie ma ReClaw.exe." }
        $pkg = $exe.Directory

        Zamknij-TenReClaw
        Start-Sleep -Milliseconds 500
        New-Item -ItemType Directory $ReClawDir -Force | Out-Null
        # nadpisuje pliki gry, zostawia save\ i data\
        robocopy $pkg.FullName $ReClawDir /E /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "Kopiowanie paczki nie powiodlo sie (robocopy $LASTEXITCODE)." }
        Set-Content $znacznik $nowa
        Remove-Item $Tmp -Recurse -Force
        Write-Host "ReClaw zaktualizowany: $ReClawDir"
    }
}

if (-not (Test-Path (Join-Path $ReClawDir "ReClaw.exe"))) { throw "Nie ma $ReClawDir\ReClaw.exe - uruchom bez -BezPobierania." }

# --- 2. Zapis (raz) -------------------------------------------------------------
$saveDst = Join-Path $ReClawDir "save"
$saveZnacznik = Join-Path $saveDst ".zapis-skopiowany"
if (-not (Test-Path $saveZnacznik)) {
    if (Test-Path $SaveSrc) {
        Krok "Kopiuje zapis z builds\save (jednorazowo)"
        New-Item -ItemType Directory $saveDst -Force | Out-Null
        robocopy $SaveSrc $saveDst /E /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "Kopiowanie zapisu nie powiodlo sie (robocopy $LASTEXITCODE)." }
        Set-Content $saveZnacznik (Get-Date -Format 'yyyy-MM-dd HH:mm')
    } else {
        Write-Host "Brak $SaveSrc - zapis nie skopiowany." -ForegroundColor Yellow
    }
}

# --- 2b. Zapis na 100 % (raz) ----------------------------------------------------
# SAVES*.XML: 14 poziomow, punkty kontrolne 0-2 (jak w trybie "wszystkie poziomy");
# port_settings.txt: gra ukonczona, wszyscy bossowie (Kody - kod Konami - nie sa zapisywane)
$zapis100 = Join-Path $saveDst ".zapis-100"
if (-not (Test-Path $zapis100)) {
    Krok "Ustawiam zapis na 100 % (jednorazowo)"
    New-Item -ItemType Directory $saveDst -Force | Out-Null
    $poziomy = @("La Roca", "Battlements", "Thief's Forest", "Dark Woods", "Town", "Puerto De Lobo", "Docks",
                 "Shipyards", "Pirate's Cove", "Cliffs", "Caverns", "Undersea Caves", "Tiger Island", "Temple")
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine("<GameSaves>")
    for ($i = 0; $i -lt $poziomy.Count; $i++) {
        [void]$sb.AppendLine("    <Level>")
        [void]$sb.AppendLine("        <LevelNumber>$($i + 1)</LevelNumber>")
        [void]$sb.AppendLine("        <LevelName>$($poziomy[$i])</LevelName>")
        foreach ($cp in 0, 1, 2) {
            [void]$sb.AppendLine("        <Checkpoint>")
            [void]$sb.AppendLine("            <CheckpointNumber>$cp</CheckpointNumber>")
            [void]$sb.AppendLine("            <Score>0</Score>")
            [void]$sb.AppendLine("            <Health>100</Health>")
            [void]$sb.AppendLine("            <Lives>3</Lives>")
            [void]$sb.AppendLine("            <BulletCount>15</BulletCount>")
            [void]$sb.AppendLine("            <MagicCount>5</MagicCount>")
            [void]$sb.AppendLine("            <DynamiteCount>10</DynamiteCount>")
            [void]$sb.AppendLine("        </Checkpoint>")
        }
        [void]$sb.AppendLine("    </Level>")
    }
    [void]$sb.AppendLine("</GameSaves>")
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    foreach ($plik in "SAVES.XML", "SAVES_EASY.XML", "SAVES_SUPEREASY.XML", "SAVES_HARD.XML") {
        [System.IO.File]::WriteAllText((Join-Path $saveDst $plik), $sb.ToString(), $utf8)
    }
    # port_settings.txt: reszte ustawien zostawia
    $ust = Join-Path $saveDst "port_settings.txt"
    $linie = @()
    if (Test-Path $ust) { $linie = @(Get-Content $ust | Where-Object { $_ -notmatch '^(game_completed|bosses_unlocked|boss_reached_\d+)=' }) }
    if ($linie.Count -eq 0) { $linie = @("# ReClaw settings") }
    $linie += "bosses_unlocked=1"
    $linie += "game_completed=1"
    foreach ($b in 1..14) { $linie += "boss_reached_$b=1" }
    [System.IO.File]::WriteAllLines($ust, [string[]]$linie, $utf8)
    Set-Content $zapis100 (Get-Date -Format 'yyyy-MM-dd HH:mm')
    Write-Host "Zapis: 14 poziomow x 3 punkty kontrolne (wszystkie poziomy trudnosci), gra ukonczona, bossowie odblokowani."
}

# --- 3. Dane gry ---------------------------------------------------------------
Krok "Podpinam dane gry"
# Dowiazanie (junction) pamieta pelna sciezke: po przeniesieniu folderu z testami
# prowadzi donikad, a Test-Path dalej mowi, ze jest. Takie usuwam (samo dowiazanie,
# nigdy zwykly folder), zeby ponizej powstalo nowe.
function Usun-MartweDowiazanie($sciezka) {
    try { $atr = [System.IO.File]::GetAttributes($sciezka) } catch { return }   # nic tam nie ma
    if (-not ($atr -band [System.IO.FileAttributes]::ReparsePoint)) { return }
    try { [System.IO.Directory]::GetFileSystemEntries($sciezka) | Out-Null; return } catch { }
    cmd /c "rmdir `"$sciezka`"" | Out-Null
    Write-Host "Usunalem nieaktualne dowiazanie: $sciezka" -ForegroundColor Yellow
}
$dataPl = Join-Path $ReClawDir "data\pl"
New-Item -ItemType Directory $dataPl -Force | Out-Null
$assetsSrc = Join-Path $Oryginal "Assets"
$assetsDst = Join-Path $dataPl "Assets"
Usun-MartweDowiazanie $assetsDst
$rezSrc = Join-Path $Oryginal "CLAW.REZ"
if ((Test-Path $rezSrc) -and (Get-Item $rezSrc).Length -gt 1000000) {
    # pelny CLAW.REZ (nie atrapa 1 KB): skopiuj, jesli jeszcze go nie ma
    $rezDst = Join-Path $dataPl "CLAW.REZ"
    if (-not (Test-Path $rezDst) -or (Get-Item $rezDst).Length -ne (Get-Item $rezSrc).Length) {
        Copy-Item $rezSrc $rezDst -Force
    }
    Write-Host "CLAW.REZ skopiowany."
} elseif (Test-Path $assetsSrc) {
    if (-not (Test-Path $assetsDst)) {
        # dowiazanie katalogu (junction) - bez kopiowania i bez praw administratora
        cmd /c "mklink /J `"$assetsDst`" `"$assetsSrc`"" | Out-Null
    }
    if (-not (Test-Path (Join-Path $assetsDst "STATES"))) { throw "data\pl\Assets nie prowadzi do danych gry (brak folderu STATES): $assetsDst" }
    Write-Host "Assets z oryginalu podpiete jako data\pl\Assets."
} else {
    throw "W $Oryginal nie ma ani pelnego CLAW.REZ, ani folderu Assets."
}
# atrapa CLAW.REZ (1 KB, z CrazyHooka) przeslonilaby folder Assets - ReClaw bierze
# CLAW.REZ przed Assets, z data\pl, data i z folderu obok ReClaw.exe
foreach ($gdzie in $dataPl, (Join-Path $ReClawDir "data"), $ReClawDir) {
    $atrapa = Join-Path $gdzie "CLAW.REZ"
    if ((Test-Path $atrapa) -and (Get-Item $atrapa).Length -lt 1000000) {
        Remove-Item $atrapa -Force
        Write-Host "Usunalem atrape CLAW.REZ: $atrapa" -ForegroundColor Yellow
    }
}

# wlasne poziomy oryginalu (CUSTOM, m.in. plansze-skroty z boss-levels.bat) - ten sam folder dla ReClaw
$customSrc = Get-ChildItem $Oryginal -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -ieq 'custom' } | Select-Object -First 1
$customDst = Join-Path $dataPl "Custom"
Usun-MartweDowiazanie $customDst
if ($customSrc -and -not (Test-Path $customDst)) {
    cmd /c "mklink /J `"$customDst`" `"$($customSrc.FullName)`"" | Out-Null
    Write-Host "Wlasne poziomy oryginalu podpiete jako data\pl\Custom."
}

# --- 4. Uruchomienie -----------------------------------------------------------
# fizyka i nagrywanie przez zmienne srodowiskowe (config.xml bez zmian)
if ($Fizyka) {
    $env:RECLAW_PHYSICS = $Fizyka
    $env:RECLAW_RECORD = "1"
    Write-Host "Fizyka: $Fizyka (nagrania przyciskow: $ReClawDir\save\rec_*.txt)" -ForegroundColor Yellow
}
if (-not $Porownanie) {
    Krok "Uruchamiam ReClaw ($Galaz)"
    Zamknij-TenReClaw
    Start-Sleep -Milliseconds 300
    Start-Process (Join-Path $ReClawDir "ReClaw.exe") -WorkingDirectory $ReClawDir | Out-Null
    Write-Host ""
    Write-Host "Gotowe: ReClaw z $Galaz ($ReClawDir)." -ForegroundColor Green
    exit 0
}

Krok "Uruchamiam oryginal i ReClaw ($Galaz)"
Get-Process -Name $OryginalExe.BaseName -ErrorAction SilentlyContinue | Stop-Process -Force
Get-Process ReClaw -ErrorAction SilentlyContinue | Stop-Process -Force   # (lustro: tylko jedno okno ReClaw)
Start-Sleep -Milliseconds 500

Write-Host "Oryginal: $($OryginalExe.FullName)"
$claw = Start-Process $OryginalExe.FullName -WorkingDirectory $Oryginal -PassThru

# --- 5. Okna: ReClaw tej samej wielkosci co oryginal, obok siebie ------------------
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Okna {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hh, uint flags);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern IntPtr MonitorFromWindow(IntPtr h, uint flags);
    [DllImport("shcore.dll")] public static extern int GetDpiForMonitor(IntPtr mon, int type, out uint dx, out uint dy);
}
"@
# rozmiary w prawdziwych pikselach (bez tego Windows przelicza je przy skalowaniu 125/150 %)
[Okna]::SetProcessDPIAware() | Out-Null

function Czekaj-NaOkno($proc, $nazwa) {
    for ($i = 0; $i -lt 60; $i++) {
        $proc.Refresh()
        if ($proc.HasExited) { throw "$nazwa sie zamknal." }
        if ($proc.MainWindowHandle -ne [IntPtr]::Zero) { return $proc.MainWindowHandle }
        Start-Sleep -Milliseconds 500
    }
    throw "Nie doczekalem sie okna: $nazwa"
}

$hClaw = Czekaj-NaOkno $claw $OryginalExe.Name
Start-Sleep -Seconds 2   # (cnc-ddraw ustawia rozmiar okna chwile po starcie)

# ReClaw: wnetrze okna tej samej wielkosci co oryginalu (w pikselach); ReClaw liczy okno
# w punktach (piksele / skalowanie Windows), skala = widac 640x480 planszy jak w CLAW.EXE
$c = New-Object Okna+RECT
[Okna]::GetClientRect($hClaw, [ref]$c) | Out-Null
$wPx = $c.R - $c.L; $hPx = $c.B - $c.T
# skalowanie Windows na monitorze oryginalu (125 % = 120 dpi, 150 % = 144 dpi)
$dpi = 96
try {
    $dx = [uint32]0; $dy = [uint32]0
    $mon = [Okna]::MonitorFromWindow($hClaw, 2)
    if ([Okna]::GetDpiForMonitor($mon, 0, [ref]$dx, [ref]$dy) -eq 0 -and $dx -ge 96) { $dpi = $dx }
} catch { }
$skalaWin = $dpi / 96.0
function Ustaw-OknoReClaw($wPt, $hPt) {
    $skala = ($hPt / 480.0).ToString("0.####", [Globalization.CultureInfo]::InvariantCulture)
    $env:RECLAW_WINDOW = "${wPt}x${hPt}@$skala"
}
$zmierzone = ($wPx -ge 320 -and $hPx -ge 240)
if ($zmierzone) {
    Ustaw-OknoReClaw ([int][Math]::Round($wPx / $skalaWin)) ([int][Math]::Round($hPx / $skalaWin))
    Write-Host "Okno oryginalu: ${wPx}x${hPx} pikseli (skalowanie Windows $([int]($skalaWin * 100)) %) -> ReClaw $env:RECLAW_WINDOW"
} else {
    # nie udalo sie zmierzyc: jak okno cnc-ddraw 1148x861 przy skalowaniu 150 %
    $env:RECLAW_WINDOW = "765x574@1.195"
    Write-Host "Nie zmierzylem okna oryginalu (${wPx}x${hPx}) - ReClaw $env:RECLAW_WINDOW" -ForegroundColor Yellow
}
$env:RECLAW_MIRROR_KEYS = "1"
$reclaw = Start-Process (Join-Path $ReClawDir "ReClaw.exe") -WorkingDirectory $ReClawDir -PassThru
$hRe = Czekaj-NaOkno $reclaw "ReClaw"
Start-Sleep -Seconds 1

# sprawdzenie: gdy okno ReClaw wyszlo innej wielkosci (inne przeliczanie skalowania),
# ReClaw raz od nowa z poprawionym rozmiarem
if ($zmierzone) {
    $c2 = New-Object Okna+RECT
    [Okna]::GetClientRect($hRe, [ref]$c2) | Out-Null
    $wRe = $c2.R - $c2.L; $hRe2 = $c2.B - $c2.T
    if ($hRe2 -gt 0 -and [Math]::Abs($hRe2 - $hPx) -gt 4) {
        $m = $hPx / [double]$hRe2
        $p = $env:RECLAW_WINDOW -split '[x@]'
        Ustaw-OknoReClaw ([int][Math]::Round([int]$p[0] * $m)) ([int][Math]::Round([int]$p[1] * $m))
        Write-Host "ReClaw wyszedl ${wRe}x${hRe2} pikseli, oryginal ${wPx}x${hPx} - uruchamiam ponownie: $env:RECLAW_WINDOW" -ForegroundColor Yellow
        Stop-Process -Id $reclaw.Id -Force
        Start-Sleep -Milliseconds 500
        $reclaw = Start-Process (Join-Path $ReClawDir "ReClaw.exe") -WorkingDirectory $ReClawDir -PassThru
        $hRe = Czekaj-NaOkno $reclaw "ReClaw"
        Start-Sleep -Seconds 1
    }
}

$SWP_NOSIZE = 0x0001; $SWP_NOZORDER = 0x0004
[Okna]::ShowWindow($hClaw, 9) | Out-Null   # przywroc, gdyby byl zminimalizowany
[Okna]::ShowWindow($hRe, 9) | Out-Null
[Okna]::SetWindowPos($hClaw, [IntPtr]::Zero, 0, 0, 0, 0, $SWP_NOSIZE -bor $SWP_NOZORDER) | Out-Null
$r = New-Object Okna+RECT
[Okna]::GetWindowRect($hClaw, [ref]$r) | Out-Null
[Okna]::SetWindowPos($hRe, [IntPtr]::Zero, $r.R, 0, 0, 0, $SWP_NOSIZE -bor $SWP_NOZORDER) | Out-Null

# sterujesz w oknie oryginalu, ReClaw powtarza klawisze
[Okna]::SetForegroundWindow($hClaw) | Out-Null
Write-Host ""
Write-Host "Gotowe: oryginal z lewej, ReClaw z prawej. Graj w oknie oryginalu." -ForegroundColor Green
