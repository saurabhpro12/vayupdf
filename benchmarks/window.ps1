param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Pdf,[string]$Output='measurement.json')
$ErrorActionPreference='Stop'
$clock=[Diagnostics.Stopwatch]::StartNew()
$p=Start-Process $Exe -ArgumentList ('"'+(Resolve-Path $Pdf).Path+'"') -PassThru
try {
    do {
        $p.Refresh()
        if ($p.HasExited -or $clock.Elapsed.TotalSeconds -gt 60) { throw 'Document window failed to open' }
        Start-Sleep -Milliseconds 10
    } until ($p.MainWindowHandle -and $p.MainWindowTitle.Contains(' / '))
    $windowMs=$clock.Elapsed.TotalMilliseconds
    $p.WaitForInputIdle(60000) | Out-Null
    $samples=1..20 | ForEach-Object { $p.Refresh(); $p.WorkingSet64; Start-Sleep -Milliseconds 100 }
    $p.Refresh()
    Add-Type -AssemblyName System.Drawing
    Add-Type @'
using System;
using System.Runtime.InteropServices;
public class WindowCapture {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int left,top,right,bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
}
'@
    $rect=New-Object WindowCapture+Rect
    if ([WindowCapture]::GetWindowRect($p.MainWindowHandle,[ref]$rect)) {
        $image=New-Object Drawing.Bitmap ($rect.right-$rect.left),($rect.bottom-$rect.top)
        $graphics=[Drawing.Graphics]::FromImage($image)
        $dc=$graphics.GetHdc()
        try { $captured=[WindowCapture]::PrintWindow($p.MainWindowHandle,$dc,2) }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        if ($captured) { $image.Save([IO.Path]::ChangeExtension($Output,'png'),[Drawing.Imaging.ImageFormat]::Png) }
        $image.Dispose()
    }
    [ordered]@{
        computer=(Get-CimInstance Win32_ComputerSystem | Select-Object Model,TotalPhysicalMemory)
        cpu=(Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name)
        os=[Environment]::OSVersion.VersionString
        documentBytes=(Get-Item $Pdf).Length
        executableBytes=(Get-Item $Exe).Length
        windowWithPageCountMs=$windowMs
        meanWorkingSetBytes=($samples | Measure-Object -Average).Average
        peakWorkingSetBytes=$p.PeakWorkingSet64
        cpuSeconds=$p.TotalProcessorTime.TotalSeconds
        sampleCount=$samples.Count
    } | ConvertTo-Json | Set-Content $Output
} finally {
    if (!$p.HasExited) { $null=$p.CloseMainWindow(); if (!$p.WaitForExit(5000)) { $p.Kill() } }
}
