; The installer: for the person at this computer only, so that no administrator password is asked. What the user made stays when the program is removed.
#define Version GetStringFileInfo("..\dist\Amvon\Amvon.exe", "ProductVersion")

[Setup]
AppId={{6B0C6B52-7E0D-4B52-9F6E-3A1D0B7C24E1}
AppName=Amvon
AppVersion={#Version}
AppVerName=Amvon {#Version}
AppPublisher=Amvon
AppPublisherURL=https://github.com/ashseryoja/amvon
VersionInfoVersion={#Version}
DefaultDirName={autopf}\Amvon
DefaultGroupName=Amvon
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename=Amvon-{#Version}-Setup
SetupIconFile=Amvon.ico
UninstallDisplayIcon={app}\Amvon.exe
UninstallDisplayName=Amvon
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
AppMutex=Amvon-is-running
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "hy"; MessagesFile: "compiler:Languages\Armenian.isl"

[CustomMessages]
en.Presentation=Presentation
ru.Presentation=Презентация
hy.Presentation=Ներկայացում
en.OpenWith=Offer Amvon in “Open with” for presentations (.pro)
ru.OpenWith=Предлагать Amvon в меню «Открыть с помощью» для презентаций (.pro)
hy.OpenWith=Առաջարկել Amvon-ը «Բացել հետևյալով» ցանկում ներկայացումների համար (.pro)

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "files"; Description: "{cm:OpenWith}"; GroupDescription: "{cm:AdditionalIcons}"

[InstallDelete]
; Parts of the version before, so that nothing old is left beside the new.
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\multimedia"
Type: files; Name: "{app}\*.dll"

[Files]
Source: "..\dist\Amvon\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Amvon"; Filename: "{app}\Amvon.exe"; AppUserModelID: "Amvon.Amvon"
Name: "{autodesktop}\Amvon"; Filename: "{app}\Amvon.exe"; Tasks: desktopicon; AppUserModelID: "Amvon.Amvon"

[Registry]
Root: HKA; Subkey: "Software\Classes\Amvon.Presentation"; ValueType: string; ValueData: "{cm:Presentation}"; Flags: uninsdeletekey; Tasks: files
Root: HKA; Subkey: "Software\Classes\Amvon.Presentation\DefaultIcon"; ValueType: string; ValueData: "{app}\Amvon.exe,1"; Tasks: files
Root: HKA; Subkey: "Software\Classes\Amvon.Presentation\shell\open\command"; ValueType: string; ValueData: """{app}\Amvon.exe"" ""%1"""; Tasks: files
; Beside the programs that open such files already: which one opens them by a double click stays the user's choice.
Root: HKA; Subkey: "Software\Classes\.pro\OpenWithProgids"; ValueType: string; ValueName: "Amvon.Presentation"; ValueData: ""; Flags: uninsdeletevalue; Tasks: files

[Run]
Filename: "{app}\Amvon.exe"; Description: "{cm:LaunchProgram,Amvon}"; Flags: nowait postinstall skipifsilent
