; Installer Windows per il plugin OBS. I parametri arrivano dal workflow (ISCC /D...).
#ifndef AppName
  #define AppName "Aux Outputs for OBS"
#endif
#ifndef PluginName
  #define PluginName "aux-outputs-for-obs"
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef OutName
  #define OutName "aux-outputs-for-obs-setup"
#endif

[Setup]
; Stesso AppId delle versioni precedenti: il nuovo installer aggiorna quello vecchio
AppId={{46283090-00A1-4CCC-9DD3-BD21E19CEC12}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Luca
AppPublisherURL=https://github.com/lucajoebar/aux-outputs-for-obs
; Cartella consigliata dalla wiki del template OBS (non la cartella del programma)
DefaultDirName={commonappdata}\obs-studio\plugins\{#PluginName}
; Fino alla 0.7 la cartella aveva un altro nome: non riusare quella dell'installazione precedente
UsePreviousAppDir=no
DisableDirPage=yes
DirExistsWarning=no
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename={#OutName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName}

[Languages]
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[InstallDelete]
; Versione precedente con il vecchio nome: se restasse, OBS caricherebbe due copie del plugin
Type: filesandordirs; Name: "{commonappdata}\obs-studio\plugins\obs-aux-outputs"
; Fino alla 1.0.1 la dll stava in bin\64bit (formato che OBS 33 segna come "Legacy"): ora sta
; accanto a data. Se la vecchia copia restasse, OBS la segnalerebbe come duplicato.
Type: filesandordirs; Name: "{app}\bin"
; Fino alla 1.2 il plugin portava con sé libomt e libvmx: ora l'invio OMT è compilato nel plugin
Type: files; Name: "{app}\libomt.dll"
Type: files; Name: "{app}\libvmx.dll"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
italian.FinishedLabel=Installazione completata. Chiudi e riapri OBS Studio: il pannello si trova in Visualizza > Pannelli > Aux Outputs.
english.FinishedLabel=Installation complete. Close and reopen OBS Studio: the dock is in View > Docks > Aux Outputs.
