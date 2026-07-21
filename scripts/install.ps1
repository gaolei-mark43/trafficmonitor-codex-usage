[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$TrafficMonitorDir
)

$ErrorActionPreference = 'Stop'
$repository = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repository 'build\x64\Release\LocalCodexUsage.dll'
$plugins = Join-Path ([IO.Path]::GetFullPath($TrafficMonitorDir)) 'plugins'

if (-not (Test-Path -LiteralPath $source)) {
    throw 'Build output is missing. Run scripts\build.ps1 first.'
}
if (-not (Test-Path -LiteralPath (Join-Path $TrafficMonitorDir 'TrafficMonitor.exe'))) {
    throw 'TrafficMonitor.exe was not found in the requested directory.'
}
if (Get-Process TrafficMonitor -ErrorAction SilentlyContinue) {
    throw 'Exit TrafficMonitor before installing the plugin.'
}

New-Item -ItemType Directory -Path $plugins -Force | Out-Null
Copy-Item -LiteralPath $source -Destination (Join-Path $plugins 'LocalCodexUsage.dll') -Force
Unblock-File -LiteralPath (Join-Path $plugins 'LocalCodexUsage.dll')

