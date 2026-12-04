<#
.SYNOPSIS
  Reads Hikvision device model / firmware / serial / MAC with SADP discovery
  (the same broadcast the Hikvision SADP Tool uses).

.DESCRIPTION
  No login, no ISAPI, no settings change. Sends one SADP "inquiry" to the local
  network (UDP multicast 239.255.255.250:37020) and prints what the devices answer.
  Copy the printed table (also saved as version_<time>.txt next to this script).

.EXAMPLE
  .\Get-HikvisionVersion.ps1 -CameraIP 192.168.1.66
  .\Get-HikvisionVersion.ps1            # list every Hikvision device on the network
#>
param(
    [string]$CameraIP = '',
    [int]$WaitSeconds = 4
)

$ErrorActionPreference = 'Stop'
$group = [Net.IPAddress]::Parse('239.255.255.250')
$sadpPort = 37020

# Pick the network card that faces the camera (UDP connect sends nothing).
$localIP = $null
if ($CameraIP) {
    $u = New-Object Net.Sockets.UdpClient; $u.Connect($CameraIP, 9); $localIP = $u.Client.LocalEndPoint.Address; $u.Close()
}

$udp = New-Object Net.Sockets.UdpClient
$udp.Client.SetSocketOption([Net.Sockets.SocketOptionLevel]::Socket, [Net.Sockets.SocketOptionName]::ReuseAddress, $true)
$udp.Client.Bind((New-Object Net.IPEndPoint([Net.IPAddress]::Any, $sadpPort)))
if ($localIP) {
    $udp.JoinMulticastGroup($group, $localIP)
    $udp.Client.SetSocketOption([Net.Sockets.SocketOptionLevel]::IP, [Net.Sockets.SocketOptionName]::MulticastInterface, $localIP.GetAddressBytes())
} else { $udp.JoinMulticastGroup($group) }

$probe = '<?xml version="1.0" encoding="utf-8"?><Probe><Uuid>' + ([guid]::NewGuid().ToString().ToUpper()) + '</Uuid><Types>inquiry</Types></Probe>'
$bytes = [Text.Encoding]::UTF8.GetBytes($probe)
[void]$udp.Send($bytes, $bytes.Length, (New-Object Net.IPEndPoint($group, $sadpPort)))

$found = @{}
$udp.Client.ReceiveTimeout = 500
$end = (Get-Date).AddSeconds($WaitSeconds)
while ((Get-Date) -lt $end) {
    try {
        $ep = New-Object Net.IPEndPoint([Net.IPAddress]::Any, 0)
        $data = $udp.Receive([ref]$ep)
        $xml = [Text.Encoding]::UTF8.GetString($data)
        if ($xml -notmatch '<ProbeMatch') { continue }
        $f = [ordered]@{}
        foreach ($m in [regex]::Matches($xml, '<([A-Za-z0-9]+)>([^<]*)</\1>')) { $f[$m.Groups[1].Value] = $m.Groups[2].Value }
        $ip = $f['IPv4Address']; if (-not $ip) { $ip = $ep.Address.ToString() }
        $found[$ip] = $f
    } catch { }
}
$udp.Close()

function V([System.Collections.IDictionary]$f, [string]$k) { if ($f.Contains($k)) { return $f[$k] } else { return '-' } }

$out = New-Object System.Collections.ArrayList
$ips = @($found.Keys | Sort-Object { [version]$_ })
if ($CameraIP) { $ips = @($ips | Where-Object { $_ -eq $CameraIP }) }
if ($ips.Count -eq 0) {
    [void]$out.Add("No SADP answer from $(if ($CameraIP) { $CameraIP } else { 'any device' }) within $WaitSeconds s. (Devices that answered: $(@($found.Keys) -join ', '))")
}
foreach ($ip in $ips) {
    $f = $found[$ip]
    [void]$out.Add("Camera model and version ($ip)")
    [void]$out.Add("Item`tValue")
    [void]$out.Add("Model`t" + (V $f 'DeviceDescription'))
    [void]$out.Add("Device type code`t" + (V $f 'DeviceType'))
    [void]$out.Add("Firmware`t" + (V $f 'SoftwareVersion'))
    [void]$out.Add("Encoder (DSP)`t" + (V $f 'DSPVersion'))
    [void]$out.Add("Serial number`t" + (V $f 'DeviceSN'))
    [void]$out.Add("MAC`t" + (V $f 'MAC'))
    [void]$out.Add("IP / mask / gateway`t" + (V $f 'IPv4Address') + ' / ' + (V $f 'IPv4SubnetMask') + ' / ' + (V $f 'IPv4Gateway'))
    [void]$out.Add("HTTP port / SDK port`t" + (V $f 'HttpPort') + ' / ' + (V $f 'CommandPort'))
    [void]$out.Add("Activated`t" + (V $f 'Activated'))
    [void]$out.Add("Last boot`t" + (V $f 'BootTime'))
    [void]$out.Add("All SADP fields:")
    foreach ($k in $f.Keys) { if ($k -notin @('Uuid', 'Types', 'Salt')) { [void]$out.Add("  $k = $($f[$k])") } }
    [void]$out.Add('')
}
$file = Join-Path $PSScriptRoot ('version_' + (Get-Date -Format 'yyyyMMdd_HHmmss') + '.txt')
$out | Set-Content -Path $file -Encoding UTF8
$out | ForEach-Object { Write-Host $_ }
Write-Host "Saved: $file" -ForegroundColor Cyan
