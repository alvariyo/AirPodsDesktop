# SPDX-License-Identifier: GPL-3.0-only
# Builds only the optional user-mode client. Never runs Setup or modifies the installed copy.
param([string]$BuildRoot = (Join-Path $PSScriptRoot '..\..\Build\WPods'))
$ErrorActionPreference = 'Stop'
$revision = '06671c10a2beb8c8179cb21a697dad31a618c5e8'
$source = Join-Path $BuildRoot 'source'
if (Test-Path $source) { throw 'Choose a clean BuildRoot for the WPods source checkout.' }
git clone --depth 1 --branch v0.4.5 https://github.com/FPNDev/wpods.git $source
if ($LASTEXITCODE -ne 0 -or (git -C $source rev-parse HEAD) -ne $revision) {
    throw 'WPods source revision mismatch.'
}
$tray = Join-Path $source 'src\WPods\Ui\TrayApp.cs'
$text = [IO.File]::ReadAllText($tray)
foreach ($change in @(
    @{ Before = '_service.Start();'; After = '_service.Start(); _ = ServeDesktopAsync(); WatchPortablePanel();' },
    @{ Before = '_exiting = true;'; After = '_exiting = true; _desktopStop.Cancel();' }
)) {
    if ([regex]::Matches($text, [regex]::Escape($change.Before)).Count -ne 1) {
        throw 'Unexpected WPods application lifecycle.'
    }
    $text = $text.Replace($change.Before, $change.After)
}
[IO.File]::WriteAllText($tray, $text)
Copy-Item (Join-Path $PSScriptRoot 'TrayApp.AirPodsDesktop.cs') (Split-Path $tray)
Copy-Item (Join-Path $PSScriptRoot 'TrayApp.Portable.cs') (Split-Path $tray)
# A temporary executable must not become a login item or remove the regular client's entry.
$startup = Join-Path $source 'src\WPods\Core\StartupRegistration.cs'
$startupText = [IO.File]::ReadAllText($startup)
$line = 'using RegistryKey key = Registry.CurrentUser.CreateSubKey(RunKey);'
if (!$startupText.Contains($line)) { throw 'Unexpected WPods startup registration.' }
[IO.File]::WriteAllText($startup, $startupText.Replace($line, 'if (Environment.GetEnvironmentVariable("APD_PANEL_PID") is not null) return; ' + $line))
# Only the managed assembly is deployed. Native audio models belong to the stock client.
$project = Join-Path $source 'src\WPods\WPods.csproj'
[xml]$xml = Get-Content -Raw -LiteralPath $project
foreach ($item in $xml.SelectNodes('//Content[@Include]')) {
    if ($item.GetAttribute('Include').StartsWith('..\..\.build\native\')) {
        $null = $item.ParentNode.RemoveChild($item)
    }
}
$xml.Save($project)
Push-Location $source
try {
    dotnet build src/WPods/WPods.csproj -c Release -p:Version=0.4.5 -o ../managed
    if ($LASTEXITCODE -ne 0) { throw 'WPods managed build failed.' }
    New-Item -ItemType Directory -Force ../client | Out-Null
    Copy-Item ../managed/WPods.dll, LICENSE, THIRD-PARTY-NOTICES.txt ../client
    # Carry the exact corresponding source, including the integration, with the managed assembly.
    git archive --format=zip --output=../client/upstream-source.zip HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Could not archive WPods sources.' }
    Copy-Item "$PSScriptRoot\Build.ps1","$PSScriptRoot\TrayApp.AirPodsDesktop.cs","$PSScriptRoot\TrayApp.Portable.cs","$PSScriptRoot\README.md" ../client
} finally {
    Pop-Location
}
