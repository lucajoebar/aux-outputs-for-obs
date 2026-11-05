; Installer Windows per il plugin OBS. I parametri arrivano dal workflow (ISCC /D...).
#ifndef AppName
  #define AppName "Aux Outputs"
#endif
#ifndef PluginName
  #define PluginName "obs-aux-outputs"
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef OutName
  #define OutName "obs-aux-outputs-setup"
#endif

[Setup]
AppId={{46283090-00A1-4CCC-9DD3-BD21E19CEC12}
AppName={#AppName} (plugin per OBS Studio)
AppVersion={#AppVersion}
AppPublisher=Luca
DefaultDirName={commonappdata}\obs-studio\plugins\{#PluginName}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename={#OutName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName} (plugin per OBS Studio)

[Languages]
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
italian.FinishedLabel=Installazione completata. Chiudi e riapri OBS Studio: il pannello si trova in Visualizza > Pannelli > Aux Outputs.
