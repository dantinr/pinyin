param(
    [string]$InstallRoot = (Join-Path $env:ProgramFiles 'PrivatePinyin'),
    [switch]$CheckOnly,
    [switch]$ElevatedChild
)
$ErrorActionPreference = 'Stop'
$failure = 1
try {
    if (-not [Environment]::Is64BitProcess -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') {
        throw '安装包仅支持 Windows x64，请使用 64 位 Windows PowerShell。'
    }
    . (Join-Path $PSScriptRoot 'package-common.ps1')
    $source = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\', '/')
    if (-not $ElevatedChild) { Write-Output '正在校验拼音隐私输入法安装包…' }
    $manifest = Read-PinyinPackage $source
    if ($CheckOnly) { Write-Output "拼音隐私输入法 $($manifest.version) 的安装包校验通过。"; exit 0 }
    $destination = Join-Path ([IO.Path]::GetFullPath($InstallRoot)) $manifest.version
    $restart = $false
    if (-not (Test-PinyinAdministrator)) {
        if ($ElevatedChild) { throw '未获得管理员权限。' }
        Write-Output "即将安装到 $destination"
        Write-Output '请确认 Windows 管理员提示，等待文件复制、运行库检查和输入法注册完成。'
        $result = Invoke-PinyinElevated $PSCommandPath @('-InstallRoot', ('"' + $InstallRoot + '"'))
        $restart = $result -eq 3010
    } else {
        $failure = 10
        $destination = Copy-PinyinPackage $source $InstallRoot
        $failure = 11
        if ((Get-PinyinRuntimeVersion) -lt [version]$manifest.runtimeVersion) {
            $runtime = Start-Process -FilePath (Join-Path $destination 'vc_redist.x64.exe') -ArgumentList @('/install', '/quiet', '/norestart') -WindowStyle Hidden -Wait -PassThru
            if ($runtime.ExitCode -notin @(0, 3010)) { throw "VC++ 运行库安装失败，退出代码 $($runtime.ExitCode)。" }
            $restart = $runtime.ExitCode -eq 3010
        }
        $failure = 12
        $previous = Get-PinyinRegisteredDll
        try {
            $dll = Join-Path $destination 'private_pinyin_ime.dll'
            & (Join-Path $destination 'scripts/register-ime.ps1') -DllPath $dll | Out-Null
            if ((Get-PinyinRegisteredDll) -ne $dll) { throw '未检测到新版输入法注册信息。' }
        } catch {
            $registrationError = $_
            if ($previous -and (Test-Path -LiteralPath $previous -PathType Leaf)) {
                try { & (Join-Path $destination 'scripts/register-ime.ps1') -DllPath $previous | Out-Null }
                catch { $failure = 13; throw '新版注册失败，也未能恢复原版本。请重新安装原版本。' }
            }
            throw $registrationError
        }
        if ($ElevatedChild) {
            if ($restart) { exit 3010 }
            exit 0
        }
    }
    # Keep the result visible in the original console after the UAC window closes.
    Write-Output ''
    Write-Output "拼音隐私输入法 $($manifest.version) 安装成功！"
    Write-Output "安装目录为 $destination"
    if ($restart) { Write-Output '请先保存工作并重启电脑，以完成 VC++ 运行库更新。' }
    Write-Output ''
    Write-Output '1. 重新打开记事本，点击空白处。'
    Write-Output '2. 按 Win + 空格，选择「拼音隐私输入法」。'
    Write-Output '3. 若显示「英」，单按 Shift 切到「中」。输入 nihao，按空格选出「你好」。'
    Write-Output ''
    Write-Output '安装不会更改默认输入法。其他已打开的应用重新启动后会加载新版。'
    Write-Output '请保留安装目录。更多帮助见该目录中的 README.txt。'
    exit 0
} catch {
    Write-Host "安装未完成。$($_.Exception.Message)" -ForegroundColor Red
    exit $failure
}
