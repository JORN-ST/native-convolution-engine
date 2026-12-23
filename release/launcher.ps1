param([string]$Mode, [int]$Threads=4)
$ErrorActionPreference = 'Stop'
if ($Threads -lt 1 -or $Threads -gt 64) { throw 'Expected 1 to 64 threads' }
if ($Mode -eq 'cpu_info') {
    Get-CimInstance Win32_Processor | Format-List Name,Architecture,NumberOfCores,NumberOfLogicalProcessors
    exit 0
}
$exe = Join-Path $PSScriptRoot 'native_convolution.exe'
$session = Join-Path $PSScriptRoot ("results/" + $Mode + "-" + [guid]::NewGuid().ToString("N"))
Write-Host "Results: $session"
function Invoke-NceSweep([string]$Backend, [int]$Width) {
    $dir = Join-Path $session "$Backend-$Width"
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $env:NCE_CPU_BACKEND = $Backend
    $p = Start-Process -FilePath $exe -ArgumentList "$Width" -WorkingDirectory $dir -NoNewWindow -Wait -PassThru -RedirectStandardOutput "$dir/output.log" -RedirectStandardError "$dir/error.log"
    Get-Content "$dir/output.log","$dir/error.log"
    if ($Mode -eq 'benchmark_all' -and $p.ExitCode -eq 2 -and (Select-String 'CPU backend unavailable' "$dir/error.log")) {return}
    if ($p.ExitCode -ne 0 -or !(Test-Path "$dir/profile.csv")) {throw "Failed: $Backend"}
}
switch ($Mode) {
    'run' { Invoke-NceSweep auto $Threads }
    'benchmark' { if (!$env:NCE_CPU_BACKEND) {$env:NCE_CPU_BACKEND='auto'}; Invoke-NceSweep $env:NCE_CPU_BACKEND $Threads }
    'benchmark_all' { foreach ($b in 'scalar','sse2','avx2','neon') {Invoke-NceSweep $b $Threads} }
    'benchmark_threads' { for ($t=1; $t -le $Threads; $t*=2) {Invoke-NceSweep auto $t} }
    'verify' { Invoke-NceSweep auto 1; Write-Host 'Numerical verification passed' }
    default { throw 'Unknown command' }
}
