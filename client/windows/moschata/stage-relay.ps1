param([Parameter(Mandatory=$true)][string]$Destination)
$ErrorActionPreference = 'Stop'
$revision = 'github.com/rasincaredy-cmd/moschata-vpn-android/go_client@v0.0.0-20261220080956-ae2ca108b52a'
$android = go mod download -json $revision | ConvertFrom-Json
if ($LASTEXITCODE -or $android.Sum -ne 'h1:5tcQTAUbORxdoGyH/quydlM9IpfYRZdYi/lzOst9Bgk=') {
    throw 'Could not verify the Moschata Android relay sources'
}
$files = @(
    'creds_teams.go', 'creds_teams_store.go', 'dispatcher.go', 'flow_pin.go', 'group.go',
    'liveness.go', 'namegen.go', 'obfs.go', 'protocol.go', 'raw_diag.go',
    'rtp_streams.go', 'session.go', 'stats.go', 'turn_endpoint.go', 'wrap.go',
    'errhint.go', 'liveness_test.go', 'obfs_test.go', 'turn_endpoint_test.go',
    'flow_pin_test.go', 'group_retry_test.go', 'config_gate_test.go'
)
foreach ($file in $files) {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $android.Dir $file))
    [IO.File]::WriteAllBytes((Join-Path $Destination $file), $bytes)
}
$utf8 = New-Object Text.UTF8Encoding($false)
function Replace-RelayCode([string]$file, [string]$from, [string]$to) {
    $path = Join-Path $Destination $file
    $code = [IO.File]::ReadAllText($path).Replace([string][char]13, '')
    if (!$code.Contains($from)) {throw "Moschata Android source changed in $file"}
    [IO.File]::WriteAllText($path, $code.Replace($from, $to), $utf8)
}

$source = [IO.File]::ReadAllText((Join-Path $android.Dir 'creds.go')).Replace([string][char]13,'')
$start = $source.IndexOf('type TurnCredentials struct')
$end = $source.IndexOf('var globalCaptchaLockout', $start)
$cacheStart = $source.IndexOf('type credentialSource func')
$cacheEnd = $source.IndexOf('func fetchCachedVKCredentials', $cacheStart)
if ($start -lt 0 -or $end -lt 0 -or $cacheStart -lt 0 -or $cacheEnd -lt 0) {throw 'Moschata Android credential cache source changed'}
$header = @'
package main

import (
    "context"
    "fmt"
    "log"
    "strings"
    "sync"
    "sync/atomic"
    "time"
)
'@
[IO.File]::WriteAllText((Join-Path $Destination 'relay_credentials.go'),
    $header + [char]10 + $source.Substring($start,$end-$start) + $source.Substring($cacheStart,$cacheEnd-$cacheStart), $utf8)

Replace-RelayCode 'creds_teams.go' 'tlsclient.WithTimeoutSeconds(20),' 'tlsclient.WithTimeoutSeconds(20), tlsclient.WithDialer(relayDialer),'
Replace-RelayCode 'creds_teams.go' 'truncateVKCallsLog(v, 120)' 'string([]rune(v)[:min(120, len([]rune(v)))])'
Replace-RelayCode 'creds_teams_store.go' 'raw, err := os.ReadFile(path)' 'raw, err := readRelayCache(path)'
Replace-RelayCode 'creds_teams_store.go' '_, err = tmp.Write(data)' '_, err = writeRelayCache(tmp, data)'
Replace-RelayCode 'group.go' 'markDiagCredsFailed()' 'relayReport(ctx, "teams")'
Replace-RelayCode 'group.go' 'markDiagCredsReady()' 'relayReport(ctx, "step_relay")'
Replace-RelayCode 'group.go' 'invalidateInjectedTurnCreds(hash)' ''
Replace-RelayCode 'group.go' 'log.Printf("[ВОРКЕР #%d] Фатальная ошибка: %s", wid, errStr)' 'relayReport(ctx, relayFailure(errStr)); log.Printf("[ВОРКЕР #%d] Фатальная ошибка: %s", wid, errStr)'
Replace-RelayCode 'turn_endpoint.go' 'd := net.Dialer{Timeout: turnDialTimeout}' 'd := relayDialer'
Replace-RelayCode 'turn_endpoint.go' 'd.DialContext(ctx, "tcp", t.Addr)' 'd.DialContext(ctx, "tcp4", t.Addr)'
$udp = @'
	resolved, err := net.ResolveUDPAddr("udp", t.Addr)
	if err != nil {
		return nil, nil, fmt.Errorf("резолв TURN: %w", err)
	}
	c, err := net.DialUDP("udp", nil, resolved)
'@
Replace-RelayCode 'turn_endpoint.go' $udp.Replace([string][char]13,'') @'
	socket, err := relayDialer.DialContext(ctx, "udp4", t.Addr)
'@
Replace-RelayCode 'turn_endpoint.go' '_ = c.SetReadBuffer(socketBufSize)' 'c := socket.(*net.UDPConn); _ = c.SetReadBuffer(socketBufSize)'
foreach ($file in @('session.go','group.go','relay_credentials.go')) {
    Replace-RelayCode $file 'getVkAuthMode()' 'vkAuthModeTeams'
}

Replace-RelayCode 'protocol.go' 'conf, err = RequestConfig(conn, port, device, password)' 'relayReport(ctx, "step_config"); conf, err = RequestConfig(conn, port, device, password)'
