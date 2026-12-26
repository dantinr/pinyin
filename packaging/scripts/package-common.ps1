Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Read-PinyinPackage([string]$Root) {
    $rootPath = [IO.Path]::GetFullPath($Root).TrimEnd('\', '/')
    try {
        $manifest = Get-Content -LiteralPath (Join-Path $rootPath 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    } catch { throw '无法读取 manifest.json。请重新下载并完整解压 ZIP 安装包。' }
    if ($manifest.format -ne 1 -or $manifest.architecture -ne 'x64' -or $manifest.version -notmatch '^\d+\.\d+\.\d+$') {
        throw '不支持此安装包格式或版本。请下载 Windows x64 安装包。'
    }
    $null = [version]$manifest.runtimeVersion
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($file in $manifest.files) {
        if ($file.path -notmatch '^[a-zA-Z0-9_.\-/]+$' -or $file.sha256 -notmatch '^[0-9a-fA-F]{64}$') {
            throw '安装包文件清单无效。请重新下载并解压。'
        }
        $path = [IO.Path]::GetFullPath((Join-Path $rootPath $file.path))
        if (-not $path.StartsWith($rootPath + '\', [StringComparison]::OrdinalIgnoreCase) -or -not $seen.Add($path)) {
            throw '安装包中有越界或重复的文件路径，已停止操作。'
        }
        if (-not (Test-Path -LiteralPath $path -PathType Leaf) -or
            (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $file.sha256) {
            throw "文件缺失或已被修改。请重新完整解压安装包，检查 $($file.path)。"
        }
    }
    foreach ($required in @('private_pinyin_ime.dll', 'private_pinyin.exe', 'private_pinyin_demo.exe', 'private_pinyin_settings.exe', 'private_pinyin_sync.exe',
                           'data/base.tsv', 'vc_redist.x64.exe', 'scripts/register-ime.ps1', 'scripts/unregister-ime.ps1',
                           'scripts/install.ps1', 'scripts/uninstall.ps1', 'scripts/package-common.ps1', 'install.cmd', 'uninstall.cmd')) {
        if (-not $seen.Contains([IO.Path]::GetFullPath((Join-Path $rootPath $required)))) {
            throw "安装包不完整，缺少 $required。请重新下载并完整解压。"
        }
    }
    return $manifest
}

function Test-PinyinAdministrator {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Invoke-PinyinElevated([string]$Script, [string[]]$Arguments = @()) {
    $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $command = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $Script + '"'), '-ElevatedChild') + $Arguments
    try {
        $child = Start-Process -FilePath $powershell -Verb RunAs -ArgumentList $command -WindowStyle Hidden -Wait -PassThru
    } catch { throw '未能以管理员身份启动。请重新运行并确认 Windows 管理员提示。' }
    # Report the child stage in the original console, including a requested runtime restart.
    switch ($child.ExitCode) {
        0    { return 0 }
        3010 { return 3010 }
        10   { throw '复制安装文件失败。请检查安装目录权限，确认未安装文件内容不同的同版本程序。' }
        11   { throw 'VC++ 运行库安装失败。请重启后再试，或先运行包内的 vc_redist.x64.exe。' }
        12   { throw '输入法注册失败。请重启后重试，或联系管理员检查安装权限。' }
        13   { throw '新版注册失败，也未能恢复原版本。请重新安装原版本。' }
        14   { throw '未能关闭词库同步。请先在设置中关闭云同步，再卸载。' }
        15   { throw '未能注销输入法。请从当前安装目录重新运行 uninstall.cmd。' }
        default { throw "管理员操作未完成，退出代码 $($child.ExitCode)。请检查安装包是否完整。" }
    }
}

function Get-PinyinRegisteredDll {
    $key = 'Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Classes\CLSID\{4EA569F1-AF1C-4AA6-8AB8-A6CCAEC31E15}\InprocServer32'
    if (-not (Test-Path -LiteralPath $key)) { return $null }
    return (Get-Item -LiteralPath $key).GetValue('')
}

function Get-PinyinRuntimeVersion {
    $latest = [version]'0.0'
    foreach ($prefix in @('SOFTWARE', 'SOFTWARE\WOW6432Node')) {
        $key = 'Registry::HKEY_LOCAL_MACHINE\' + $prefix + '\Microsoft\VisualStudio\14.0\VC\Runtimes\x64'
        if (-not (Test-Path -LiteralPath $key)) { continue }
        $runtime = Get-ItemProperty -LiteralPath $key
        if ($runtime.Installed -ne 1) { continue }
        $version = [version]$runtime.Version.TrimStart('v', 'V')
        if ($version -gt $latest) { $latest = $version }
    }
    return $latest
}

function Copy-PinyinPackage([string]$Source, [string]$InstallRoot) {
    $sourcePath = [IO.Path]::GetFullPath($Source).TrimEnd('\', '/')
    $manifest = Read-PinyinPackage $sourcePath
    $root = [IO.Path]::GetFullPath($InstallRoot).TrimEnd('\', '/')
    $destination = Join-Path $root $manifest.version
    if ($destination -eq $sourcePath) { return $destination }
    if (Test-Path -LiteralPath $destination) {
        $null = Read-PinyinPackage $destination
        if ((Get-FileHash -LiteralPath (Join-Path $sourcePath 'manifest.json')).Hash -ne
            (Get-FileHash -LiteralPath (Join-Path $destination 'manifest.json')).Hash) {
            throw '已安装相同版本，但文件内容不同。请使用更新版本的安装包。'
        }
        return $destination
    }
    $staging = Join-Path $root ($manifest.version + '.staging-' + [Guid]::NewGuid().ToString('N'))
    try {
        $null = New-Item -ItemType Directory -Path $staging -Force
        foreach ($relative in @($manifest.files.path) + @('manifest.json')) {
            $target = Join-Path $staging $relative
            $null = New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force
            Copy-Item -LiteralPath (Join-Path $sourcePath $relative) -Destination $target
        }
        $null = Read-PinyinPackage $staging
        # Both absolute directories must remain inside the selected install root.
        foreach ($path in @($staging, $destination)) {
            if (-not [IO.Path]::GetFullPath($path).StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) {
                throw '安装目录超出指定范围，已停止安装。'
            }
        }
        Move-Item -LiteralPath $staging -Destination $destination
        return $destination
    } finally {
        if (Test-Path -LiteralPath $staging) {
            if (-not [IO.Path]::GetFullPath($staging).StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) {
                throw '临时目录超出指定范围，已停止清理。'
            }
            Remove-Item -LiteralPath $staging -Recurse -Force
        }
    }
}
