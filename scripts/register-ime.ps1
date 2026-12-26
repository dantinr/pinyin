param([string]$DllPath = (Join-Path $PSScriptRoot '..\build\Release\private_pinyin_ime.dll'))
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw '请使用 64 位 PowerShell 注册输入法。' }
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw '注册输入法需要管理员权限。请以管理员身份运行 PowerShell。'
}
$dll = (Resolve-Path -LiteralPath $DllPath).Path
$dictionary = Join-Path (Split-Path -Parent $dll) 'data\base.tsv'
if (-not (Test-Path -LiteralPath $dictionary -PathType Leaf)) { throw "找不到基础词库文件 $dictionary" }
$registrar = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
$process = Start-Process -FilePath $registrar -ArgumentList @('/s', ('"' + $dll + '"')) -WindowStyle Hidden -PassThru -Wait
if ($process.ExitCode -ne 0) { throw "注册输入法失败，regsvr32 退出代码为 $($process.ExitCode)。" }
Write-Output '拼音隐私输入法已注册。重新打开应用，按 Win + 空格选择「拼音隐私输入法」。'
Write-Output '请保留此目录下的 DLL 和 data 文件夹。系统默认输入法未更改。'
