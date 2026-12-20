param(
    [string]$Build = "$PSScriptRoot/../build",
    [string]$Destination = "$PSScriptRoot/../portable",
    [string]$Prefix = 'C:/msys64/ucrt64'
)
$ErrorActionPreference = 'Stop'
$bin = Join-Path $Prefix 'bin'
$plugins = Join-Path $Prefix 'share/qt6/plugins'
$objdump = Join-Path $bin 'objdump.exe'
$env:PATH = "$bin;$env:PATH"
$pending = [Collections.Generic.Queue[string]]::new()
$seen = @{}

function Copy-Component([string]$Source, [string]$Subdirectory) {
    $directory = Join-Path $Destination $Subdirectory
    [IO.Directory]::CreateDirectory($directory) | Out-Null
    $target = Join-Path $directory ([IO.Path]::GetFileName($Source))
    Copy-Item -LiteralPath $Source -Destination $target -Force
    $pending.Enqueue($target)
}

Copy-Component (Join-Path $Build 'Merka.exe') '.'
Copy-Component (Join-Path $plugins 'platforms/qwindows.dll') 'platforms'
Copy-Component (Join-Path $plugins 'imageformats/qico.dll') 'imageformats'
while ($pending.Count -gt 0) {
    $component = $pending.Dequeue()
    $imports = & $objdump -p $component
    if ($LASTEXITCODE -ne 0) { throw "Cannot inspect $component" }
    foreach ($line in $imports) {
        if ($line -notmatch 'DLL Name:\s*(.+?)\s*$') { continue }
        $name = $Matches[1]
        $source = Join-Path $bin $name
        if (!$seen.ContainsKey($name) -and (Test-Path -LiteralPath $source)) {
            $seen[$name] = $true
            Copy-Component $source '.'
        }
    }
}
@('[Paths]', 'Prefix=.', 'Plugins=.') | Set-Content -Encoding ascii (Join-Path $Destination 'qt.conf')
Write-Output (Resolve-Path (Join-Path $Destination 'Merka.exe'))

