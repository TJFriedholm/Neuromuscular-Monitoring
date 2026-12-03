# Follow a file only. This viewer never opens COM5 or sends board commands.
$taskRoot = Split-Path -Parent $PSScriptRoot
$sessionPath = Join-Path $taskRoot 'validation\hardware\live-session.json'
$session = Get-Content -Raw -LiteralPath $sessionPath | ConvertFrom-Json
if (-not (Test-Path -LiteralPath $session.log)) { throw 'Live capture log does not exist.' }
if ((Get-Date).ToUniversalTime() -gt [DateTime]::Parse($session.viewer_deadline_utc).ToUniversalTime()) {
    throw 'This live session expired. Ask for a new capture.'
}
Write-Host 'Watching the shared boot log. This terminal does not own COM5.'
Write-Host 'Press Ctrl+C to stop viewing.'
[System.IO.File]::WriteAllText($session.ready, $session.token)
Get-Content -LiteralPath $session.log -Tail 60 -Wait
