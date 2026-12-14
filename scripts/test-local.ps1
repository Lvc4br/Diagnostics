param([string]$ResultsDirectory = "")
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false
$kitRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$manifest = Join-Path $kitRoot "SHA256SUMS.txt"
if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) {
    Write-Error "Manifesto SHA256SUMS.txt ausente."
    exit 3
}
foreach ($line in Get-Content -LiteralPath $manifest) {
    $parts = $line -split '\s{2}', 2
    if ($parts.Count -ne 2) {
        Write-Error "Linha inválida no manifesto SHA-256."
        exit 3
    }
    $file = Join-Path $kitRoot $parts[1]
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        Write-Error "Arquivo do kit ausente: $($parts[1])"
        exit 3
    }
    $actualHash = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    if ($actualHash -ne $parts[0]) {
        Write-Error "SHA-256 divergente: $($parts[1])"
        exit 3
    }
}
Write-Host "Integridade do kit: SHA-256 conferido."
if (-not [Environment]::Is64BitOperatingSystem) { Write-Error "Este kit requer Windows x64."; exit 2 }
if ([string]::IsNullOrWhiteSpace($ResultsDirectory)) {
    $ResultsDirectory = Join-Path $kitRoot ("test-results\" + (Get-Date -Format "yyyyMMdd-HHmmss"))
}
New-Item -ItemType Directory -Force -Path $ResultsDirectory | Out-Null
$results = New-Object System.Collections.Generic.List[object]

function Invoke-NativeTest {
    param([string]$Name,[string]$Executable,[object[]]$Arguments = @(),[int]$ExpectedExitCode = 0)
    $logPath = Join-Path $ResultsDirectory ($Name + ".log")
    if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) {
        $results.Add([pscustomobject]@{Test=$Name;Status="FAIL";ExitCode=$null;ExpectedExitCode=$ExpectedExitCode;Log=$logPath;Detail="Executável ausente: $Executable"})
        Write-Host "[FAIL] $Name - executável ausente"
        return $null
    }
    Push-Location $kitRoot
    try {
        $output = @(& $Executable @Arguments 2>&1)
        $exitCode = $LASTEXITCODE
        $outputText = ($output | ForEach-Object { $_.ToString() }) -join [Environment]::NewLine
        Set-Content -LiteralPath $logPath -Value $outputText -Encoding UTF8
    } catch {
        $exitCode = -999
        $outputText = $_.Exception.ToString()
        Set-Content -LiteralPath $logPath -Value $outputText -Encoding UTF8
    } finally { Pop-Location }
    $passed = ($exitCode -eq $ExpectedExitCode)
    $status = if ($passed) { "PASS" } else { "FAIL" }
    $results.Add([pscustomobject]@{Test=$Name;Status=$status;ExitCode=$exitCode;ExpectedExitCode=$ExpectedExitCode;Log=$logPath;Detail=$outputText})
    Write-Host ("[{0}] {1} (exit={2}; esperado={3})" -f $status,$Name,$exitCode,$ExpectedExitCode)
    return $outputText
}

$crypto = Join-Path $kitRoot "ipc_crypto_tests.exe"
$bootstrap = Join-Path $kitRoot "bootstrap_handoff_smoke.exe"
$runtime = Join-Path $kitRoot "runtime_smoke.exe"
$inspector = Join-Path $kitRoot "diag_inspect.exe"
$supervisor = Join-Path $kitRoot "diagnostics_supervisor.exe"
$supervisorSmoke = Join-Path $kitRoot "supervisor_smoke.exe"
$bridgeSmoke = Join-Path $kitRoot "runtime_supervisor_smoke.exe"

Write-Host "Diagnostics - kit local de testes Windows x64"
Write-Host "Pasta: $kitRoot"
Write-Host "Resultados: $ResultsDirectory"
Invoke-NativeTest -Name "01-ipc-crypto-primitives" -Executable $crypto | Out-Null
Invoke-NativeTest -Name "02-bootstrap-secret-handoff" -Executable $bootstrap | Out-Null

$runtimeData = Join-Path $ResultsDirectory "runtime-data"
Invoke-NativeTest -Name "03-runtime-journal-recovery" -Executable $runtime -Arguments @($runtimeData) | Out-Null
$journal = Join-Path $runtimeData "events.bin"
if (Test-Path -LiteralPath $journal -PathType Leaf) {
    $hashBefore = (Get-FileHash -LiteralPath $journal -Algorithm SHA256).Hash
    $inspectorLog = Join-Path $ResultsDirectory "04-inspector-detects-corruption.log"
    $inspectorStdout = Join-Path $ResultsDirectory "04-inspector.stdout.log"
    $inspectorStderr = Join-Path $ResultsDirectory "04-inspector.stderr.log"
    $inspectorProcess = Start-Process -FilePath $inspector -ArgumentList ('"' + $journal + '"') -Wait -PassThru -NoNewWindow -RedirectStandardOutput $inspectorStdout -RedirectStandardError $inspectorStderr
    $inspectorExit = $inspectorProcess.ExitCode
    $inspectorOutputText = (Get-Content -LiteralPath $inspectorStdout -Raw -ErrorAction SilentlyContinue) + (Get-Content -LiteralPath $inspectorStderr -Raw -ErrorAction SilentlyContinue)
    Set-Content -LiteralPath $inspectorLog -Value $inspectorOutputText -Encoding UTF8
    $hashAfter = (Get-FileHash -LiteralPath $journal -Algorithm SHA256).Hash
    $inspectorPassed = ($inspectorExit -eq 4) -and ($hashBefore -eq $hashAfter) -and ($inspectorOutputText -match "INVALID record") -and ($inspectorOutputText -match "original file was not modified")
    $status = if ($inspectorPassed) { "PASS" } else { "FAIL" }
    $results.Add([pscustomobject]@{Test="04-inspector-detects-corruption";Status=$(if ($inspectorExit -eq 4) { "PASS" } else { "FAIL" });ExitCode=$inspectorExit;ExpectedExitCode=4;Log=$inspectorLog;Detail=$inspectorOutputText})
    $results.Add([pscustomobject]@{Test="05-inspector-preserves-corrupt-journal";Status=$status;ExitCode=$null;ExpectedExitCode=$null;Log=$inspectorLog;Detail="SHA256 antes/depois: $hashBefore / $hashAfter"})
    Write-Host ("[{0}] 04-inspector-detects-corruption (exit={1}; esperado=4)" -f $(if ($inspectorExit -eq 4) { "PASS" } else { "FAIL" }),$inspectorExit)
    Write-Host "[$status] 05-inspector-preserves-corrupt-journal"
} else {
    $results.Add([pscustomobject]@{Test="05-inspector-preserves-corrupt-journal";Status="SKIP";ExitCode=$null;ExpectedExitCode=$null;Log="";Detail="Journal ausente porque o teste Runtime não o produziu."})
    Write-Host "[SKIP] 05-inspector-preserves-corrupt-journal"
}

Invoke-NativeTest -Name "06-supervisor-named-pipe" -Executable $supervisorSmoke -Arguments @($supervisor,(Join-Path $ResultsDirectory "supervisor-data")) | Out-Null
Invoke-NativeTest -Name "07-runtime-supervisor-restart-replay" -Executable $bridgeSmoke -Arguments @($supervisor,(Join-Path $ResultsDirectory "runtime-supervisor-replay")) | Out-Null

$summaryPath = Join-Path $ResultsDirectory "summary.json"
$results | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $summaryPath -Encoding UTF8
$failed = @($results | Where-Object { $_.Status -eq "FAIL" }).Count
$passed = @($results | Where-Object { $_.Status -eq "PASS" }).Count
$skipped = @($results | Where-Object { $_.Status -eq "SKIP" }).Count
$architecture = if ([Environment]::Is64BitOperatingSystem) { "x64" } else { "x86" }
$report = @("Diagnostics - resultado do teste local",("Data: " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss")),("Windows: " + [Environment]::OSVersion.VersionString),("Arquitetura do SO: " + $architecture),("PASS: $passed"),("FAIL: $failed"),("SKIP: $skipped"),"","Consulte os arquivos .log e summary.json nesta pasta.")
$report | Set-Content -LiteralPath (Join-Path $ResultsDirectory "REPORT.txt") -Encoding UTF8
Write-Host ""
Write-Host "Resultado: PASS=$passed FAIL=$failed SKIP=$skipped"
Write-Host "Relatório: $(Join-Path $ResultsDirectory 'REPORT.txt')"
if ($failed -gt 0) { exit 1 }
exit 0
