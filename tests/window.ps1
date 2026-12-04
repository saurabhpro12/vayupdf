param([string]$Exe,[string]$First,[string]$Second)
$ErrorActionPreference='Stop'
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class ReaderUI {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr hwnd,int msg,IntPtr wp,IntPtr lp);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetMenu(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr menu,int index);
    [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr menu,int index);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuString(IntPtr menu,int id,System.Text.StringBuilder text,int cap,int flags);
}
'@
function Find-Command([IntPtr]$menu,[string]$prefix) {
    for($i=0;$i -lt [ReaderUI]::GetMenuItemCount($menu);$i++) {
        $buffer=[Text.StringBuilder]::new(256)
        $null=[ReaderUI]::GetMenuString($menu,$i,$buffer,256,1024)
        if($buffer.ToString().Replace('&','').StartsWith($prefix)) {return [ReaderUI]::GetMenuItemID($menu,$i)}
        $sub=[ReaderUI]::GetSubMenu($menu,$i)
        if($sub -ne [IntPtr]::Zero){$id=Find-Command $sub $prefix;if($id -gt 0){return $id}}
    }
    return -1
}
$p=Start-Process $Exe -ArgumentList ('"'+(Resolve-Path $First).Path+'" "'+(Resolve-Path $Second).Path+'"') -PassThru
try {
    if(!$p.WaitForInputIdle(20000)){throw 'Window failed to initialize'}
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do {$p.Refresh();Start-Sleep -Milliseconds 50} until($p.MainWindowTitle.Contains((Split-Path $Second -Leaf)) -or $timer.Elapsed.TotalSeconds -gt 15)
    if(!$p.MainWindowTitle.Contains((Split-Path $Second -Leaf))){throw 'Second tab missing'}
    $hwnd=$p.MainWindowHandle
    function Invoke-CommandInReader([string]$prefix) {
        $id=Find-Command ([ReaderUI]::GetMenu($hwnd)) $prefix
        if($id -lt 1){throw "Missing menu command $prefix"}
        $null=[ReaderUI]::SendMessage($hwnd,273,[IntPtr]$id,[IntPtr]::Zero)
        $p.Refresh()
    }
    Invoke-CommandInReader 'Next document'
    if(!$p.MainWindowTitle.Contains((Split-Path $First -Leaf))){throw 'Switch tab failed'}
    foreach($command in 'Zoom in','Zoom out','Fit page','Two-page spread','Show or hide sidebar','Show or hide sidebar'){
        Invoke-CommandInReader $command
    }
    $children=@(Get-CimInstance Win32_Process -Filter "ParentProcessId = $($p.Id)" | Where-Object Name -eq 'VayuPDF.exe')
    if($children.Count -ne 2){throw 'Expected one rendering worker per document'}
    $children | ForEach-Object {Stop-Process -Id $_.ProcessId -Force}
    Invoke-CommandInReader 'Fit page'
    $timer.Restart()
    do {
        Start-Sleep -Milliseconds 150
        $new=@(Get-CimInstance Win32_Process -Filter "ParentProcessId = $($p.Id)" | Where-Object Name -eq 'VayuPDF.exe')
    } until($new.Count -ge 1 -or $timer.Elapsed.TotalSeconds -gt 10)
    if(!$new.Count){throw 'Worker did not restart'}
    Invoke-CommandInReader 'Close'
    if(!$p.MainWindowTitle.Contains((Split-Path $Second -Leaf))){throw 'Closing tab failed'}
} finally {
    if(!$p.HasExited){$null=$p.CloseMainWindow();if(!$p.WaitForExit(5000)){$p.Kill()}}
}
