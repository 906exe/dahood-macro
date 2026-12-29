# Smoke test de bout en bout : lance le build de test de l'app (qui ne retient
# que les evenements injectes), un journal clavier, injecte C puis XButton1
# maintenu, puis un second maintien interrompu par Fin (panique), verifie
# l'ordre et les delais des touches dans le journal, capture l'UI pendant le
# maintien (Macro 2 en cours) puis en pause.
# Script volontairement en ASCII pur (PowerShell 5.1 lit les .ps1 sans BOM en ANSI).
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
$src = @('macro_core', 'macro_engine', 'config_io', 'win_input', 'app_win32') | ForEach-Object { "$root\src\$_.cpp" }
$resObj = "$root\src\app_res.o"
$testExe = "$PSScriptRoot\DaHoodMacroTest.exe"
$loggerExe = "$PSScriptRoot\key_logger.exe"
$logPath = "$PSScriptRoot\smoke_keys.log"
$uiPath = "$PSScriptRoot\smoke_ui.png"
$holdUiPath = "$PSScriptRoot\smoke_ui_hold.png"

# 1. Compiler les ressources (icone) puis le build de test de l'application
& windres "$root\src\app.rc" -O coff -o $resObj
if ($LASTEXITCODE -ne 0) { Write-Host 'SMOKE TEST: FAIL (compilation ressources)'; exit 1 }
& g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -DDH_TEST_ALLOW_INJECTED -municode -mwindows -static -static-libgcc -static-libstdc++ -o $testExe @src $resObj -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { Write-Host 'SMOKE TEST: FAIL (compilation app)'; exit 1 }

# 2. Compiler le journal clavier
& g++ -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -static -static-libgcc -static-libstdc++ -o $loggerExe "$PSScriptRoot\key_logger.cpp" -luser32 -lwinmm
if ($LASTEXITCODE -ne 0) { Write-Host 'SMOKE TEST: FAIL (compilation journal)'; exit 1 }

# 3. Nettoyer les artefacts precedents
foreach ($f in @($logPath, "$PSScriptRoot\dahood_macro.ini", $uiPath, $holdUiPath)) {
    if (Test-Path $f) { Remove-Item $f -Force }
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;

public static class NativeInput {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    public struct MOUSEINPUT { public int dx, dy; public uint mouseData, dwFlags, time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Sequential)]
    public struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Explicit)]
    public struct INPUT {
        [FieldOffset(0)] public uint type;
        [FieldOffset(8)] public MOUSEINPUT mi;
        [FieldOffset(8)] public KEYBDINPUT ki;
    }
    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint SendInput(uint nInputs, INPUT[] pInputs, int cbSize);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int X, int Y, int cx, int cy, uint uFlags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int X, int Y);
    [DllImport("user32.dll", SetLastError = true)] static extern IntPtr OpenInputDesktop(uint flags, bool inherit, uint access);
    [DllImport("user32.dll", SetLastError = true)] static extern bool CloseDesktop(IntPtr hDesktop);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool GetUserObjectInformationW(IntPtr hObj, int index, System.Text.StringBuilder info, int length, out int needed);

    // Vrai si le bureau d'entree actif est le bureau utilisateur normal.
    // Faux si la session est verrouillee ou sur un bureau securise (SendInput et captures y sont bloques).
    public static bool IsDefaultDesktopActive() {
        IntPtr h = OpenInputDesktop(0, false, 0x0001);
        if (h == IntPtr.Zero) { return false; }
        try {
            System.Text.StringBuilder sb = new System.Text.StringBuilder(256);
            int needed;
            if (!GetUserObjectInformationW(h, 2, sb, sb.Capacity * 2, out needed)) { return false; }
            return sb.ToString() == "Default";
        } finally { CloseDesktop(h); }
    }

    // Appui + relachement dans le meme lot SendInput (touches virtuelles).
    public static void KeyTap(ushort vk) {
        INPUT[] a = new INPUT[2];
        a[0].type = 1; a[0].ki = new KEYBDINPUT { wVk = vk, wScan = 0, dwFlags = 0, time = 0, dwExtraInfo = IntPtr.Zero };
        a[1].type = 1; a[1].ki = new KEYBDINPUT { wVk = vk, wScan = 0, dwFlags = 0x0002, time = 0, dwExtraInfo = IntPtr.Zero };
        SendInput(2, a, Marshal.SizeOf(typeof(INPUT)));
    }

    // Bouton lateral souris X1 (XBUTTON1).
    public static void XButton(bool down) {
        INPUT[] a = new INPUT[1];
        a[0].type = 0;
        a[0].mi = new MOUSEINPUT { dx = 0, dy = 0, mouseData = 0x0001, dwFlags = down ? 0x0080u : 0x0100u, time = 0, dwExtraInfo = IntPtr.Zero };
        SendInput(1, a, Marshal.SizeOf(typeof(INPUT)));
    }
}
'@

# Capture facultative de la fenetre : ignoree si la session de bureau n'est pas
# accessible (poste verrouille), sans faire echouer le test fonctionnel.
$shotWarning = $null
function Save-WindowShot([IntPtr]$window, [string]$path) {
    try {
        $r = New-Object NativeInput+RECT
        [NativeInput]::GetWindowRect($window, [ref]$r) | Out-Null
        $w = $r.Right - $r.Left
        $h = $r.Bottom - $r.Top
        $bmp = New-Object System.Drawing.Bitmap $w, $h
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($r.Left, $r.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
        $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose()
        $bmp.Dispose()
    } catch {
        $script:shotWarning = $_.Exception.Message
    }
}

if (-not [NativeInput]::IsDefaultDesktopActive()) {
    Write-Host 'SMOKE TEST: SKIP (session de bureau verrouillee ou indisponible : injection et captures impossibles)'
    if (Test-Path $testExe) { Remove-Item $testExe -Force }
    Pop-Location
    exit 0
}

$logger = $null
$app = $null
$failure = $null

try {
    # 4. Demarrer le journal (12 s)
    $logger = Start-Process -FilePath $loggerExe -ArgumentList "12000 `"$logPath`"" -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 300

    # 5. Demarrer l'application de test
    $app = Start-Process -FilePath $testExe -PassThru
    $deadline = (Get-Date).AddSeconds(5)
    while ((Get-Date) -lt $deadline) {
        $app.Refresh()
        if ($app.MainWindowHandle -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 50
    }
    if ($app.MainWindowHandle -eq [IntPtr]::Zero) { throw 'fenetre de l''application introuvable' }
    Start-Sleep -Milliseconds 500

    $hwnd = $app.MainWindowHandle
    [NativeInput]::ShowWindow($hwnd, 5) | Out-Null
    [NativeInput]::SetWindowPos($hwnd, [IntPtr](-1), 0, 0, 0, 0, 0x0003) | Out-Null
    [NativeInput]::SetForegroundWindow($hwnd) | Out-Null
    [NativeInput]::SetCursorPos(20, 20) | Out-Null
    Start-Sleep -Milliseconds 200

    # 6. Scenario A : appui C, puis XButton1 maintenu ~350 ms
    [NativeInput]::KeyTap(0x43)
    Start-Sleep -Milliseconds 700
    [NativeInput]::XButton($true)
    Start-Sleep -Milliseconds 200
    Save-WindowShot $hwnd $holdUiPath   # etat "Macro 2 en cours" pendant le maintien
    Start-Sleep -Milliseconds 150
    [NativeInput]::XButton($false)
    Start-Sleep -Milliseconds 400

    # 6b. Scenario B : XButton1 maintenu, interrompu par Fin (panique).
    # Le relachement puis un nouvel appui de XButton1 ne doivent rien emettre
    # tant que les macros sont en pause.
    [NativeInput]::XButton($true)
    Start-Sleep -Milliseconds 350
    [NativeInput]::KeyTap(0x23)
    Start-Sleep -Milliseconds 200
    [NativeInput]::XButton($false)
    Start-Sleep -Milliseconds 100
    [NativeInput]::XButton($true)
    Start-Sleep -Milliseconds 120
    [NativeInput]::XButton($false)
    Start-Sleep -Milliseconds 300

    # 7. Capture de la fenetre (etat en pause apres la panique)
    Save-WindowShot $hwnd $uiPath
}
catch {
    $failure = $_.Exception.Message
}
finally {
    if ($app -and -not $app.HasExited) {
        $app.CloseMainWindow() | Out-Null
        if (-not $app.WaitForExit(3000)) { try { $app.Kill() } catch { } }
    }
    if ($logger -and -not $logger.HasExited) { try { $logger.Kill() } catch { } }
    Start-Sleep -Milliseconds 200
}

# 8. Lire et verifier le journal
$events = @()
if (Test-Path $logPath) {
    foreach ($line in Get-Content -Path $logPath) {
        if ($line -match '^t=(\d+) (DOWN|UP) 0x([0-9A-F]{2}) injected$') {
            $t = [long]$Matches[1]
            $isDown = $Matches[2] -eq 'DOWN'
            $vk = [Convert]::ToInt32($Matches[3], 16)
            if (@(0x43, 0xBE, 0x36, 0x33, 0x53, 0x58) -contains $vk) {
                $events += [pscustomobject]@{ T = $t; Down = $isDown; Vk = $vk }
            }
        }
    }
}

$dn = [string][char]0x2193
$up = [string][char]0x2191
$labels = @{ 0x43 = 'C'; 0xBE = '.'; 0x36 = '6'; 0x33 = '3'; 0x53 = 'S'; 0x58 = 'X' }
$tokens = @()
foreach ($e in $events) {
    if ($e.Down) { $tokens += ($labels[[int]$e.Vk] + $dn) } else { $tokens += ($labels[[int]$e.Vk] + $up) }
}
$actual = $tokens -join ' '
$expected = "C$dn C$up .$dn .$up 6$dn 6$up 3$dn 3$up S$dn X$dn X$up S$up S$dn X$dn X$up S$up"

function First-T($vk, $down) {
    $hit = $events | Where-Object { $_.Vk -eq $vk -and $_.Down -eq $down } | Select-Object -First 1
    if ($null -eq $hit) { return $null }
    return [long]$hit.T
}

$problems = @()
if ($failure) { $problems += $failure }
if ($actual -ne $expected) { $problems += "sequence attendue: $expected / obtenue: $actual" }

$tDot = First-T 0xBE $true
$t6 = First-T 0x36 $true
$t3 = First-T 0x33 $true
$tS = First-T 0x53 $true
$tXUp = First-T 0x58 $false
$d1 = $null
$d2 = $null
$holdDur = $null

if ($null -ne $tDot -and $null -ne $t6) {
    $d1 = $t6 - $tDot
    if ($d1 -lt 150 -or $d1 -gt 500) { $problems += "delai . -> 6 hors plage [150,500]: $d1 ms" }
} else { $problems += 'evenements . ou 6 manquants' }

if ($null -ne $t6 -and $null -ne $t3) {
    $d2 = $t3 - $t6
    if ($d2 -lt 150 -or $d2 -gt 500) { $problems += "delai 6 -> 3 hors plage [150,500]: $d2 ms" }
} else { $problems += 'evenements 6 ou 3 manquants' }

if ($null -ne $tS -and $null -ne $tXUp) {
    $holdDur = $tXUp - $tS
    if ($holdDur -lt 300) { $problems += "duree du hold trop courte (<300 ms): $holdDur ms" }
} else { $problems += 'evenements S ou X up manquants' }

if ($problems.Count -eq 0) {
    $shotNote = ''
    if ($shotWarning) { $shotNote = " ; captures ignorees (bureau indisponible)" }
    Write-Host "SMOKE TEST: PASS ($actual ; .->6=$d1 ms ; 6->3=$d2 ms ; hold=$holdDur ms$shotNote)"
    $code = 0
}
else {
    Write-Host 'SMOKE TEST: FAIL'
    foreach ($p in $problems) { Write-Host "  - $p" }
    if (Test-Path $logPath) {
        Write-Host '--- journal ---'
        Get-Content $logPath | ForEach-Object { Write-Host $_ }
    }
    $code = 1
}

if (Test-Path $logPath) { Remove-Item $logPath -Force }
if (Test-Path $testExe) { Remove-Item $testExe -Force }
Pop-Location
exit $code
