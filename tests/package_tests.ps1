param([Parameter(Mandatory = $true)][string]$PackageDir)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$checks = 0
function Check([bool]$Condition, [string]$Message) {
    $script:checks++
    if (-not $Condition) { throw $Message }
}
function Rejects([scriptblock]$Action, [string]$Message) {
    $rejected = $false
    try { $null = & $Action } catch { $rejected = $true }
    Check $rejected $Message
}
function Write-Manifest([string]$Root, $Manifest) {
    [IO.File]::WriteAllText((Join-Path $Root 'manifest.json'), ($Manifest | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
}
function Test-Launcher([string]$Folder, [string]$Action, [int]$Expected) {
    $process = [Diagnostics.Process]::new()
    $info = $process.StartInfo
    $info.FileName = $env:ComSpec
    $info.Arguments = "/d /c $Action.cmd"
    $info.WorkingDirectory = $Folder
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardInput = $info.RedirectStandardOutput = $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    try {
        $null = $process.Start()
        $process.StandardInput.WriteLine(' ')
        $process.StandardInput.Close()
        if (!$process.WaitForExit(15000)) { $process.Kill(); throw "$Action.cmd did not exit." }
        $output = $process.StandardOutput.ReadToEnd()
        $errors = $process.StandardError.ReadToEnd()
        Check ($process.ExitCode -eq $Expected -and !$errors) "$Action.cmd exit $($process.ExitCode). $errors"
        Check ($output.Contains('按任意键关闭此窗口') -and !$output.Contains([char]0xfffd) -and
            $output.Contains('README.txt') -eq ($Expected -ne 0)) "$Action.cmd produced incorrect Chinese prompts. $output"
    } finally { $process.Dispose() }
}
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\', '/')
$workspace = Join-Path $tempRoot ('private-pinyin-package-tests-' + [Guid]::NewGuid().ToString('N'))
try {
    . (Join-Path $PackageDir 'scripts/package-common.ps1')
    $package = Read-PinyinPackage $PackageDir
    $name = '拼音隐私输入法'
    $info = (Get-Item -LiteralPath (Join-Path $PackageDir 'private_pinyin_ime.dll')).VersionInfo
    Check ($info.ProductName -eq $name -and $info.FileDescription -eq $name) 'The DLL uses a different product name.'
    foreach ($guide in @('README.txt','RELEASE_NOTES.md','docs/input-guide.md')) {
        $text = [IO.File]::ReadAllText((Join-Path $PackageDir $guide))
        Check ($text.Contains($name) -and $text.Contains('Win + 空格')) "$guide does not explain how to select the IME."
        if ($guide -ne 'docs/input-guide.md') {
            Check ($text.Contains('install.cmd') -and $text.Contains('nihao')) "$guide is missing installation or verification steps."
        }
    }
    foreach ($script in $package.files.path | Where-Object { $_ -like '*.ps1' }) {
        $bytes = [IO.File]::ReadAllBytes((Join-Path $PackageDir $script))
        Check ([BitConverter]::ToString($bytes, 0, 3) -eq 'EF-BB-BF') "$script may lose Chinese text in Windows PowerShell."
    }
    $notices = @('LICENSE', 'NOTICE', 'THIRD_PARTY_NOTICES.md', 'data/licenses/jieba-MIT.txt', 'data/licenses/phrases-MIT.txt', 'data/licenses/Unicode-3.0.txt')
    foreach ($notice in $notices) {
        Check ($package.files.path -contains $notice) "Package manifest omitted $notice."
    }
    $null = New-Item -ItemType Directory -Path $workspace
    # Use actual .cmd files with harmless stand-ins. No package payload or elevated script is run.
    $console = Join-Path $workspace '中文 安装 (test)!'
    $null = New-Item -ItemType Directory -Path (Join-Path $console 'scripts') -Force
    [IO.File]::WriteAllText((Join-Path $console 'scripts/package-common.ps1'), '# fixture')
    foreach ($action in @('install','uninstall')) {
        Copy-Item -LiteralPath (Join-Path $PackageDir "$action.cmd") -Destination $console
        Test-Launcher $console $action 1
        foreach ($code in @(0, 12)) {
            [IO.File]::WriteAllText((Join-Path $console "scripts/$action.ps1"), "exit $code")
            Test-Launcher $console $action $code
        }
    }
    $installRoot = Join-Path $workspace ('install path ' + [char]0x8bcd + [char]0x5e93)
    $installed = Copy-PinyinPackage $PackageDir $installRoot
    Check ($installed -eq (Join-Path $installRoot $package.version)) 'Package was not installed in its versioned directory.'
    $null = Read-PinyinPackage $installed
    foreach ($notice in $notices) {
        Check ((Get-FileHash -LiteralPath (Join-Path $installed $notice)).Hash -eq
            (Get-FileHash -LiteralPath (Join-Path $PackageDir $notice)).Hash) "Installation did not preserve $notice."
    }
    $dll = Join-Path $installed 'private_pinyin_ime.dll'
    $originalHash = (Get-FileHash -LiteralPath $dll).Hash
    $originalDate = (Get-Item -LiteralPath $dll).LastWriteTimeUtc
    $locked = [IO.File]::Open($dll, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        $repeated = Copy-PinyinPackage $PackageDir $installRoot
        Check ($repeated -eq $installed -and (Get-Item -LiteralPath $dll).LastWriteTimeUtc -eq $originalDate) 'Reinstallation overwrote a locked DLL.'
        $nextSource = Join-Path $workspace 'next package'
        Copy-Item -LiteralPath $PackageDir -Destination $nextSource -Recurse
        $next = Read-PinyinPackage $nextSource
        $currentVersion = [version]$next.version
        $next.version = '{0}.{1}.{2}' -f $currentVersion.Major, $currentVersion.Minor, ($currentVersion.Build + 1)
        Write-Manifest $nextSource $next
        $updated = Copy-PinyinPackage $nextSource $installRoot
        Check ($updated -ne $installed -and (Test-Path -LiteralPath (Join-Path $updated 'private_pinyin_ime.dll'))) 'Upgrade did not create a separate version directory.'
        Check ((Get-FileHash -LiteralPath $dll).Hash -eq $originalHash) 'Upgrade changed the locked previous version.'
        # A different payload claiming the same version must not overwrite it.
        $next.version = $package.version
        [IO.File]::AppendAllText((Join-Path $nextSource 'README.txt'), "`nChanged fixture.")
        ($next.files | Where-Object { $_.path -eq 'README.txt' }).sha256 = (Get-FileHash -LiteralPath (Join-Path $nextSource 'README.txt')).Hash
        Write-Manifest $nextSource $next
        Rejects { Copy-PinyinPackage $nextSource $installRoot } 'Conflicting same-version payload overwrote the existing installation.'
        Check ((Get-FileHash -LiteralPath $dll).Hash -eq $originalHash) 'Failed reinstall changed existing files.'
    } finally { $locked.Dispose() }

    # Model UAC in a separate copy. No real child process, registry access or installation.
    $mock = Join-Path $workspace 'setup console'
    Copy-Item -LiteralPath $PackageDir -Destination $mock -Recurse
    $mockCommon = Join-Path $mock 'scripts/package-common.ps1'
    [IO.File]::AppendAllText($mockCommon, @'

function Test-PinyinAdministrator { return $false }
function Get-PinyinRegisteredDll { return (Join-Path $mock 'private_pinyin_ime.dll') }
function Start-Process {
    param($FilePath, $Verb, $ArgumentList, $WindowStyle, [switch]$Wait, [switch]$PassThru)
    if ($Verb -ne 'RunAs' -or $ArgumentList -notcontains '-ElevatedChild') { throw 'Unexpected call' }
    if ($mockExit -lt 0) { throw 'Cancelled' }
    return [pscustomobject]@{ ExitCode = $mockExit }
}
'@)
    $mockManifest = Read-PinyinPackage $PackageDir
    ($mockManifest.files | Where-Object { $_.path -eq 'scripts/package-common.ps1' }).sha256 = (Get-FileHash -LiteralPath $mockCommon).Hash
    Write-Manifest $mock $mockManifest
    foreach ($mockExit in @(0,3010,10,11,12,13,-1)) {
        $messages = (& (Join-Path $mock 'scripts/install.ps1') -InstallRoot $installRoot 6>&1 | Out-String)
        if ($mockExit -in @(0,3010)) {
            Check ($LASTEXITCODE -eq 0 -and $messages.Contains("$name $($package.version) 安装成功") -and
                $messages.Contains('Win + 空格') -and $messages.Contains('nihao')) 'Missing post-UAC instructions.'
            Check ($messages.Contains('重启电脑') -eq ($mockExit -eq 3010)) 'Incorrect runtime restart prompt.'
        } else {
            Check ($LASTEXITCODE -ne 0 -and $messages.Contains('安装未完成') -and !$messages.Contains('安装成功')) 'Failed installation reported success.'
        }
    }
    foreach ($mockExit in @(0,14,15,-1)) {
        $messages = (& (Join-Path $mock 'scripts/uninstall.ps1') 6>&1 | Out-String)
        Check (($LASTEXITCODE -eq 0) -eq ($mockExit -eq 0) -and
            $messages.Contains($(if ($mockExit -eq 0) { '已卸载' } else { '卸载未完成' }))) 'Incorrect uninstall result after UAC.'
    }

    [IO.File]::AppendAllText((Join-Path $nextSource 'data/base.tsv'), "`n# changed fixture")
    Rejects { Read-PinyinPackage $nextSource } 'Modified dictionary passed the package integrity check.'
    # A traversal must be rejected before reading a matching outside file.
    $outside = Join-Path $workspace 'outside.txt'
    [IO.File]::WriteAllText($outside, 'sentinel')
    $next.files[0].path = '../outside.txt'
    $next.files[0].sha256 = (Get-FileHash -LiteralPath $outside).Hash
    Write-Manifest $nextSource $next
    Rejects { Copy-PinyinPackage $nextSource $installRoot } 'Outside file was copied into the installation.'
    Check ([IO.File]::ReadAllText($outside) -eq 'sentinel') 'Outside sentinel was modified.'
    Check (@(Get-ChildItem -LiteralPath $installRoot -Directory | Where-Object { $_.Name -like '*.staging-*' }).Count -eq 0) 'Installation retained an incomplete staging directory.'
    Write-Output "PASS: $checks package integrity/install/upgrade checks (isolated files only)."
} finally {
    if (-not [IO.Path]::GetFullPath($workspace).StartsWith($tempRoot + '\private-pinyin-package-tests-', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Invalid test workspace.'
    }
    if (Test-Path -LiteralPath $workspace) { Remove-Item -LiteralPath $workspace -Recurse -Force }
}
