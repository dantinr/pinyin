param([Parameter(Mandatory)][string]$Executable)
$ErrorActionPreference = 'Stop'
$encoding = [Text.UTF8Encoding]::new($false)
$temporaryBase = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$testRoot = [IO.Path]::GetFullPath((Join-Path $temporaryBase ('private-pinyin-agent-' + [guid]::NewGuid())))
[IO.Directory]::CreateDirectory($testRoot) | Out-Null
$script:checks = 0
function Assert-Check([bool]$Condition, [string]$Message) {
    $script:checks++
    if (-not $Condition) { throw $Message }
}
function Invoke-AgentCLI([string[]]$Arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.FileName = [IO.Path]::GetFullPath($Executable)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $encoding
    $info.StandardErrorEncoding = $encoding
    $info.Environment['LOCALAPPDATA'] = Join-Path $testRoot 'local-appdata'
    $info.Environment['USERPROFILE'] = Join-Path $testRoot 'profile'
    $info.ArgumentList.Add('lexicon')
    foreach ($argument in $Arguments) { $info.ArgumentList.Add($argument) }
    $process = [Diagnostics.Process]::new()
    $process.StartInfo = $info
    try {
        $process.Start() | Out-Null
        $out = $process.StandardOutput.ReadToEndAsync()
        $err = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(15000)) { $process.Kill($true); throw 'Agent CLI timed out' }
        $output = $out.GetAwaiter().GetResult()
        $errorText = $err.GetAwaiter().GetResult()
        return @{Code = $process.ExitCode; Json = ($output | ConvertFrom-Json); Error = $errorText}
    } finally { $process.Dispose() }
}
try {
    $db = Join-Path $testRoot 'profile\PrivatePinyin\dictionary.db'
    $legacy = Join-Path $testRoot 'profile\PrivatePinyin\words.user.tsv'
    $null = [IO.Directory]::CreateDirectory((Split-Path -Parent $legacy))
    [IO.File]::WriteAllText($legacy,"旧词`tjiu ci`t5`n",$encoding)
    $run = Invoke-AgentCLI @('list')
    Assert-Check ($run.Code -eq 0 -and $run.Json.entries -gt 60000 -and $run.Json.selections -eq 5 -and (Test-Path $db)) 'seed and legacy counts did not migrate'
    $run = Invoke-AgentCLI @('upsert','--text','测试用词','--pinyin','ce shi yong ci','--weight','9000')
    Assert-Check ($run.Code -eq 0) 'upsert failed'
    $run = Invoke-AgentCLI @('query','--pinyin','ceshiyongci')
    Assert-Check ($run.Json.candidates[0].text -eq '测试用词') 'query failed'
    $export = Join-Path $testRoot '测试导出.tsv'
    $run = Invoke-AgentCLI @('export','--file',$export)
    Assert-Check ($run.Code -eq 0 -and [IO.File]::ReadAllText($export).Contains("旧词`tjiu ci`t0`t5")) 'export missed counts'
    $run = Invoke-AgentCLI @('remove','--text','测试用词','--pinyin','ce shi yong ci')
    Assert-Check ($run.Code -eq 0) 'remove failed'
    $run = Invoke-AgentCLI @('import','--file',$export)
    Assert-Check ($run.Code -eq 0) 'restore failed'
    $run = Invoke-AgentCLI @('list')
    Assert-Check ($run.Json.selections -eq 5) 'restore doubled counts'
    $run = Invoke-AgentCLI @('disable','--name','old')
    Assert-Check ($run.Code -ne 0) 'retired dictionary toggle still active'
    Write-Output "PASS: $script:checks unified CLI checks"
} finally {
    $resolved = [IO.Path]::GetFullPath($testRoot)
    if ($resolved.StartsWith($temporaryBase.TrimEnd('\') + '\private-pinyin-agent-', [StringComparison]::OrdinalIgnoreCase)) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
