<#
.SYNOPSIS
  Capture-only test: records the network packets a camera sends to THIS PC and
  reports whether the camera tried to connect (TCP SYN) and to which port.

.DESCRIPTION
  This script never contacts the camera: no login, no ISAPI, no settings change.
  It only runs Windows' built-in packet monitor (pktmon) filtered on the camera IP.

  Needs: Windows 10 2004 or newer / Windows 11, and "Run as administrator".

  Output folder (next to this script):
    report.txt   - summary and verdict
    capture.txt  - every captured packet as text
    capture.pcapng - open in Wireshark if needed
    capture.etl  - raw pktmon file

.EXAMPLE
  .\Capture-CameraTraffic.ps1 -CameraIP 192.168.1.66 -Port 8071 -Minutes 3
#>
param(
    [Parameter(Mandatory = $true)][string]$CameraIP,
    [int]$Port = 8071,
    [double]$Minutes = 3,
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
if (-not $OutDir) { $OutDir = Join-Path $PSScriptRoot ('Capture_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$ReportFile = Join-Path $OutDir 'report.txt'
$etl = Join-Path $OutDir 'capture.etl'
$txt = Join-Path $OutDir 'capture.txt'
$pcap = Join-Path $OutDir 'capture.pcapng'

function Write-Log([string]$Text, [string]$Color = 'Gray') {
    $line = (Get-Date -Format 'HH:mm:ss') + '  ' + $Text
    Write-Host $line -ForegroundColor $Color
    Add-Content -Path $ReportFile -Value $line -Encoding UTF8
}

# Reads pktmon text output and summarises TCP traffic between the camera and this PC.
function Get-Summary([string]$TextFile, [string]$Cam, [string]$Me, [int]$WantPort) {
    $rx = [regex]'(\d{1,3}(?:\.\d{1,3}){3})\.(\d+) > (\d{1,3}(?:\.\d{1,3}){3})\.(\d+): Flags \[([^\]]*)\]'
    $tx = [regex]'\d{4}-\d{2}-\d{2} (\d{2}:\d{2}:\d{2})'
    $fromCam = 0; $syn = @{}; $answers = @{}; $times = @{}; $seenGroup = @{}
    foreach ($line in [IO.File]::ReadLines($TextFile)) {
        $m = $rx.Match($line); if (-not $m.Success) { continue }
        $g = [regex]::Match($line, 'PktGroupId (\d+)')
        if ($g.Success) { $key = $g.Groups[1].Value + '|' + $m.Value; if ($seenGroup.ContainsKey($key)) { continue }; $seenGroup[$key] = 1 }
        $src = $m.Groups[1].Value; $sport = $m.Groups[2].Value; $dst = $m.Groups[3].Value; $dport = $m.Groups[4].Value; $flags = $m.Groups[5].Value
        $t = $tx.Match($line); $ts = ''; if ($t.Success) { $ts = $t.Groups[1].Value }
        if ($src -eq $Cam) {
            $fromCam++
            if ($flags -eq 'S') {
                $k = "$dst`:$dport"
                if (-not $syn.ContainsKey($k)) { $syn[$k] = 0; $times[$k] = @($ts, $ts) }
                $syn[$k]++; $times[$k][1] = $ts
            }
        }
        elseif ($src -eq $Me -and $dst -eq $Cam) {
            $k = "$src`:$sport"
            if ($flags -match '^S\.$') { $answers[$k] = 'accepted (SYN-ACK: a program is listening)' }
            elseif ($flags -match 'R' -and -not $answers.ContainsKey($k)) { $answers[$k] = 'refused (RST: nothing listening on that port)' }
        }
    }
    return @{ FromCam = $fromCam; Syn = $syn; Answers = $answers; Times = $times; Target = "$Me`:$WantPort" }
}

"Camera packet capture  -  $(Get-Date)" | Set-Content -Path $ReportFile -Encoding UTF8

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) { Write-Log 'Please run as Administrator (right-click Command Prompt > Run as administrator).' 'Red'; exit 1 }
if (-not (Get-Command pktmon -ErrorAction SilentlyContinue)) { Write-Log 'pktmon not found: needs Windows 10 2004 or newer / Windows 11.' 'Red'; exit 1 }

# Local IP that faces the camera (UDP "connect" only picks a route, it sends nothing).
$udp = New-Object Net.Sockets.UdpClient; $udp.Connect($CameraIP, 9); $LocalIP = $udp.Client.LocalEndPoint.Address.ToString(); $udp.Close()
$listening = @(Get-NetTCPConnection -State Listen -LocalPort $Port -ErrorAction SilentlyContinue)
$owner = ''
if ($listening.Count -gt 0) { $owner = (Get-Process -Id $listening[0].OwningProcess -ErrorAction SilentlyContinue).ProcessName }
Write-Log "PC: $env:COMPUTERNAME   IP facing camera: $LocalIP   Camera: $CameraIP   Expected port: $Port" 'Cyan'
if ($owner) { Write-Log "Port $Port on this PC is being listened on by: $owner" } else { Write-Log "Nothing is listening on port $Port on this PC (a camera attempt will show as refused - that is fine for this test)." }

$started = $false
try {
    & pktmon stop 2>$null | Out-Null
    & pktmon filter remove 2>$null | Out-Null
    & pktmon filter add CameraOnly -i $CameraIP | Out-Null
    & pktmon start --capture --comp nics --pkt-size 128 --file-name $etl | Out-Null
    if ($LASTEXITCODE -ne 0) { Write-Log 'pktmon could not start.' 'Red'; exit 1 }
    $started = $true
    $end = (Get-Date).AddMinutes($Minutes)
    Write-Log ("CAPTURING packets from/to {0} until {1:HH:mm:ss}. Let containers pass the camera now. (Ctrl+C stops early)" -f $CameraIP, $end) 'Cyan'
    while ((Get-Date) -lt $end) {
        Start-Sleep -Seconds 10
        $left = [int]($end - (Get-Date)).TotalSeconds; if ($left -gt 0) { Write-Host "  ...$left s left" }
    }
}
finally {
    if ($started) {
        & pktmon stop | Out-Null
        & pktmon filter remove | Out-Null
        & pktmon etl2txt $etl --out $txt 2>$null | Out-Null
        if (-not (Test-Path $txt)) { & pktmon format $etl -o $txt 2>$null | Out-Null }
        & pktmon etl2pcap $etl --out $pcap 2>$null | Out-Null
        if (-not (Test-Path $pcap)) { & pktmon pcapng $etl -o $pcap 2>$null | Out-Null }

        Write-Log '================ RESULT ================' 'Cyan'
        if (-not (Test-Path $txt)) { Write-Log 'Could not convert the capture to text. Send capture.etl for analysis.' 'Yellow' }
        else {
            $s = Get-Summary $txt $CameraIP $LocalIP $Port
            Write-Log ("Packets from the camera to this PC: {0}" -f $s.FromCam)
            if ($s.Syn.Count -eq 0) { Write-Log 'Connection attempts (TCP SYN) from the camera: none' }
            foreach ($k in $s.Syn.Keys) {
                $ans = ''; $hit = $s.Answers.Keys | Where-Object { $_ -eq $k } | Select-Object -First 1
                if ($hit) { $ans = ' -> ' + $s.Answers[$hit] }
                Write-Log ("Connection attempts from the camera to {0}: {1} (first {2}, last {3}){4}" -f $k, $s.Syn[$k], $s.Times[$k][0], $s.Times[$k][1], $ans)
            }
            if ($s.Syn.ContainsKey($s.Target)) {
                Write-Log ("VERDICT: the camera DID try to send to {0} ({1} time(s)). ISAPI Listening is sending." -f $s.Target, $s.Syn[$s.Target]) 'Green'
            }
            elseif ($s.FromCam -eq 0) {
                $raw = @(Select-String -Path $txt -SimpleMatch -Pattern $CameraIP).Count
                if ($raw -gt 0) { Write-Log "VERDICT: unknown - capture.txt has $raw lines with the camera IP but their format was not recognised. Send capture.txt for analysis." 'Yellow' }
                else { Write-Log 'VERDICT: no packets at all from the camera reached this PC. Check the camera IP and that this PC is on the same network.' 'Yellow' }
            }
            else {
                Write-Log ("VERDICT: the camera never tried to connect to {0} during the capture. If containers passed, ISAPI Listening is not sending." -f $s.Target) 'Red'
            }
        }
        Write-Log "Files: $OutDir (report.txt, capture.txt, capture.pcapng)" 'Cyan'
    }
}
