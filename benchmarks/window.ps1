param([Parameter(Mandatory)][string]$Exe,[Parameter(Mandatory)][string]$Pdf,[string]$Output='measurement.json')
$ErrorActionPreference='Stop'
$clock=[Diagnostics.Stopwatch]::StartNew()
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class FrameProbe {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int left,top,right,bottom; }
    [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr window);
    [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr window,IntPtr dc);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window,out Rect r);
    [DllImport("gdi32.dll")] public static extern uint GetPixel(IntPtr dc,int x,int y);
}
'@
$clock.Restart()
$p=Start-Process $Exe -ArgumentList ('"'+(Resolve-Path $Pdf).Path+'"') -PassThru
try {
    do {
        $p.Refresh()
        if ($p.HasExited -or $clock.Elapsed.TotalSeconds -gt 60) { throw 'Document window failed to open' }
        Start-Sleep -Milliseconds 10
    } until ($p.MainWindowHandle -and $p.MainWindowTitle.Contains(' / '))
    $windowMs=$clock.Elapsed.TotalMilliseconds
    $p.WaitForInputIdle(60000) | Out-Null
    $firstPixelMs=$null
    if ((Split-Path $Pdf -Leaf) -eq 'sample.pdf') {
        $rect=New-Object FrameProbe+Rect
        $null=[FrameProbe]::GetClientRect($p.MainWindowHandle,[ref]$rect)
        $dc=[FrameProbe]::GetDC($p.MainWindowHandle)
        try {
            do {
                $pixel=[FrameProbe]::GetPixel($dc,[int]($rect.right/2),[int]($rect.bottom/2))
                if ($pixel -eq 0) { $firstPixelMs=$clock.Elapsed.TotalMilliseconds; break }
                Start-Sleep -Milliseconds 10
            } until ($clock.Elapsed.TotalSeconds -gt 8)
        } finally { $null=[FrameProbe]::ReleaseDC($p.MainWindowHandle,$dc) }
    }
    $workerIds=@(Get-CimInstance Win32_Process -Filter "ParentProcessId = $($p.Id)" | Where-Object Name -eq 'VayuPDF.exe' | ForEach-Object ProcessId)
    $totalSamples=@()
    $samples=1..20 | ForEach-Object { $p.Refresh(); $total=$p.WorkingSet64
        foreach ($workerId in $workerIds) { $worker=Get-Process -Id $workerId -ErrorAction SilentlyContinue; if($worker){$total+=$worker.WorkingSet64} }
        $totalSamples+=$total
        $p.WorkingSet64; Start-Sleep -Milliseconds 100 }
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
        firstObservedBlackPixelMs=$firstPixelMs
        meanCombinedWorkingSetBytes=($totalSamples | Measure-Object -Average).Average
        maxSampledCombinedWorkingSetBytes=($totalSamples | Measure-Object -Maximum).Maximum
        meanWorkingSetBytes=($samples | Measure-Object -Average).Average
        peakWorkingSetBytes=$p.PeakWorkingSet64
        cpuSeconds=$p.TotalProcessorTime.TotalSeconds
        sampleCount=$samples.Count
    } | ConvertTo-Json | Set-Content $Output
} finally {
    if (!$p.HasExited) { $null=$p.CloseMainWindow(); if (!$p.WaitForExit(5000)) { $p.Kill() } }
}
