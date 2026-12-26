param([switch]$CheckOnly, [switch]$ElevatedChild)
$ErrorActionPreference = 'Stop'
$failure = 1
try {
    if (-not [Environment]::Is64BitProcess -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') {
        throw '卸载程序仅支持 Windows x64，请使用 64 位 Windows PowerShell。'
    }
    . (Join-Path $PSScriptRoot 'package-common.ps1')
    $root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\', '/')
    $manifest = Read-PinyinPackage $root
    if ($CheckOnly) { Write-Output "拼音隐私输入法 $($manifest.version) 的卸载程序校验通过。"; exit 0 }
    $registered = Get-PinyinRegisteredDll
    if (-not $registered) { Write-Output '拼音隐私输入法尚未注册，无需卸载。'; exit 0 }
    # Only remove the registered copy when it matches the package being run.
    $installed = Split-Path -Parent $registered
    $active = Read-PinyinPackage $installed
    if ($active.version -ne $manifest.version -or
        (Get-FileHash -LiteralPath (Join-Path $root 'manifest.json')).Hash -ne
        (Get-FileHash -LiteralPath (Join-Path $installed 'manifest.json')).Hash) {
        throw "当前启用的是其他版本。请打开 $installed 并运行其中的 uninstall.cmd。"
    }
    if ([IO.Path]::GetFullPath($registered) -ne (Join-Path $installed 'private_pinyin_ime.dll')) {
        throw '当前注册的输入法与安装包不匹配。请从当前安装目录卸载。'
    }
    if (-not (Test-PinyinAdministrator)) {
        if ($ElevatedChild) { throw '未获得管理员权限。' }
        Write-Output '请确认 Windows 管理员提示以卸载拼音隐私输入法。本地词库会保留。'
        $null = Invoke-PinyinElevated $PSCommandPath
    } else {
        $failure = 14
        $syncWorker = Join-Path $installed 'private_pinyin_sync.exe'
        $syncProcess = Start-Process -FilePath $syncWorker -ArgumentList '--disable' -WindowStyle Hidden -PassThru -Wait
        if ($syncProcess.ExitCode -ne 0) { throw '未能关闭词库同步。请先在设置中关闭云同步，再卸载。' }
        $failure = 15
        & (Join-Path $installed 'scripts/unregister-ime.ps1') -DllPath $registered | Out-Null
        if ($ElevatedChild) { exit 0 }
    }
    Write-Output '拼音隐私输入法已卸载。本地词库和共用的 VC++ 运行库已保留。'
    Write-Output "关闭使用输入法的应用后，可手动删除版本目录 $installed"
    exit 0
} catch {
    Write-Host "卸载未完成。$($_.Exception.Message)" -ForegroundColor Red
    exit $failure
}
