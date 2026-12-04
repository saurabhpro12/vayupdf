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
Root: HKCU; Subkey: "Software\Classes\Applications\VayuPDF.exe\shell\open\command"; ValueType: string; ValueData: """{app}\VayuPDF.exe"" ""%1"""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Applications\VayuPDF.exe\SupportedTypes"; ValueType: string; ValueName: ".pdf"; ValueData: ""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\VayuPDF\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "VayuPDF"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\VayuPDF\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "VayuPDF.Document"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "VayuPDF"; ValueData: "Software\VayuPDF\Capabilities"; Flags: uninsdeletevalue
