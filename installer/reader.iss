[Setup]
AppName=VayuPDF
AppVersion=0.1.0
AppId=VayuPDF
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\VayuPDF
OutputDir=..\dist
OutputBaseFilename=VayuPDF-Setup-{#Arch}
Compression=lzma2
[Files]
Source: "..\stage\*"; DestDir: "{app}"; Flags: recursesubdirs
[Tasks]
Name: desktop; Description: "Create a desktop shortcut"; Flags: unchecked
[Icons]
Name: "{userprograms}\VayuPDF"; Filename: "{app}\VayuPDF.exe"
Name: "{userdesktop}\VayuPDF"; Filename: "{app}\VayuPDF.exe"; Tasks: desktop
[Registry]
Root: HKCU; Subkey: "Software\Classes\VayuPDF.Document\shell\open\command"; ValueType: string; ValueData: """{app}\VayuPDF.exe"" ""%1"""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: none; ValueName: "VayuPDF.Document"; Flags: uninsdeletevalue
