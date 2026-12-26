param([Parameter(Mandatory = $true)][string]$Executable, [Parameter(Mandatory = $true)][string]$Screenshot)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class MainMergeWindow {
    public delegate bool Visit(IntPtr window, IntPtr state);
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] public static extern bool EnumWindows(Visit visit, IntPtr state);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, Visit visit, IntPtr state);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rectangle rectangle);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr context, uint flags);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr window, int identifier);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr window);
    [StructLayout(LayoutKind.Sequential)] public struct Rectangle { public int Left, Top, Right, Bottom; }
    public static string Text(IntPtr window) {
        var text = new StringBuilder(8192); GetWindowText(window, text, text.Capacity); return text.ToString();
    }
    public static IntPtr Find(uint process, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((window, state) => {
            uint owner; GetWindowThreadProcessId(window, out owner);
            if (owner == process && Text(window) == title) { found = window; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static string Content(IntPtr window) {
        var result = new StringBuilder();
        EnumChildWindows(window, (child, state) => { result.AppendLine(GetDlgCtrlID(child) + ": " + Text(child)); return true; }, IntPtr.Zero);
        return result.ToString();
    }
}
'@
function Wait-Dialog([uint32]$OwnerId, [string]$Title) {
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    do {
        $window = [MainMergeWindow]::Find($OwnerId, $Title)
        if ($window -ne [IntPtr]::Zero -and [MainMergeWindow]::Content($window).Contains('已记录选择')) {
            return $window
        }
        Start-Sleep -Milliseconds 50
    } while ([DateTime]::UtcNow -lt $deadline)
    throw 'Settings did not load the migrated dictionary.'
}
$null = [MainMergeWindow]::SetThreadDpiAwarenessContext([IntPtr](-4))
$temporaryBase = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$workspace = Join-Path $temporaryBase ('pinyin-main-ui-' + [Guid]::NewGuid().ToString('N'))
$testProfile = Join-Path $workspace '用户 profile'
$userRoot = Join-Path $testProfile 'PrivatePinyin'
$userFile = Join-Path $userRoot 'words.user.tsv'
$mainFile = Join-Path $userRoot 'main.tsv'
$null = New-Item -ItemType Directory -Path $userRoot -Force
[IO.File]::WriteAllText($userFile, "# private-pinyin user dictionary v1`n用户合并测试词`tyong hu he bing ce shi ci`t9`n", [Text.UTF8Encoding]::new($false))
$originalUser = (Get-FileHash -LiteralPath $userFile).Hash
$process = $null
try {
    $start = [Diagnostics.ProcessStartInfo]::new([IO.Path]::GetFullPath($Executable))
    $start.UseShellExecute = $false
    $start.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    $start.EnvironmentVariables['USERPROFILE'] = $testProfile
    $start.EnvironmentVariables['LOCALAPPDATA'] = Join-Path $workspace 'appdata'
    $process = [Diagnostics.Process]::Start($start)
    $null = $process.WaitForInputIdle(10000)
    $main = Wait-Dialog $process.Id '拼音隐私输入法 · 设置'
    $content = [MainMergeWindow]::Content($main)
    if ($content -match '个人词库|合并词库|定时同步|清空个人' -or $content -notmatch '导出词库' -or
        $content -notmatch '导入词库' -or $content -notmatch '已记录选择 9 次') {
        throw "Unexpected unified dictionary settings: $content"
    }
    if (-not (Test-Path (Join-Path $userRoot 'dictionary.db')) -or (Test-Path $mainFile)) { throw 'Expected one live database' }
    if ((Get-FileHash -LiteralPath $userFile).Hash -ne $originalUser) { throw 'Migration changed original data' }
    # Render this isolated test dialog off-screen, without activating it.
    $null = [MainMergeWindow]::SetWindowPos($main, [IntPtr]::Zero, -30000, -30000, 0, 0, 0x55)
    $bounds = [MainMergeWindow+Rectangle]::new()
    $null = [MainMergeWindow]::GetWindowRect($main, [ref]$bounds)
    $bitmap = [Drawing.Bitmap]::new($bounds.Right - $bounds.Left, $bounds.Bottom - $bounds.Top, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $context = $graphics.GetHdc()
    try { if (-not [MainMergeWindow]::PrintWindow($main, $context, 2)) { throw "Cannot capture settings." } }
    finally { $graphics.ReleaseHdc($context); $graphics.Dispose() }
    try { $bitmap.Save([IO.Path]::GetFullPath($Screenshot), [Drawing.Imaging.ImageFormat]::Png) }
    finally { $bitmap.Dispose() }
    $null = [MainMergeWindow]::PostMessage($main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    if (-not $process.WaitForExit(10000)) { throw 'Settings did not close after the migration test.' }
    Write-Output 'PASS: unified dictionary summary, migration and controls'
} finally {
    if ($process -and -not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $resolved = [IO.Path]::GetFullPath($workspace)
    if ($resolved.StartsWith($temporaryBase + '\pinyin-main-ui-', [StringComparison]::OrdinalIgnoreCase)) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
