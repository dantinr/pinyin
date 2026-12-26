param([string]$DllPath = (Join-Path $PSScriptRoot '..\build\Release\private_pinyin_ime.dll'))
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw '请使用 64 位 PowerShell 注销输入法。' }
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw '注销输入法需要管理员权限。请以管理员身份运行 PowerShell。'
}
$dll = (Resolve-Path -LiteralPath $DllPath).Path
$registrar = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
$process = Start-Process -FilePath $registrar -ArgumentList @('/u', '/s', ('"' + $dll + '"')) -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw "注销输入法失败，regsvr32 退出代码为 $($process.ExitCode)。" }
Write-Output '拼音隐私输入法已注销。请关闭仍在使用输入法的应用，以释放程序文件。'
