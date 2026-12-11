#pragma once
// Dock "Aux Outputs": una barra per ogni monitor realmente disponibile.
// Supporta Preview, Program, Scene e Fonti indipendenti, thumbnail dinamico, scaling e auto-avvio.

#include <QFrame>
#include <QMap>
#include <QSize>
#include <QPointer>
#include <QSet>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <vector>
#include <obs.h>

#include "aux_bar.hpp"

class QCheckBox;
class QComboBox;
class QLabel;
class QMouseEvent;
class QPushButton;
class QMenu;
class QToolButton;
class QAction;
class QScreen;
class QVBoxLayout;

class AuxDock : public QWidget {
	Q_OBJECT
public:
	explicit AuxDock(QWidget *parent = nullptr);
	// Solo per le prove (variabile d'ambiente AUX_UI_SNAPSHOT_DIR): prepara uscite di esempio e
	// salva immagini del pannello a varie larghezze
	void DebugSnapshots(const QString &dir);
	~AuxDock() override;

	void Save(obs_data_t *data);
	void Load(obs_data_t *data);
	void ShutdownAll();
	void UpdateProgramPreview();

	// ---- API per il controllo remoto: chiamare solo dal thread dell'interfaccia ----
	struct ApiResult {
		bool ok = true;
		QString error;
	};
	void FillState(obs_data_t *out) const;
	ApiResult ApiSetSource(int aux, const QString &screenKey, const QString &spec);
	ApiResult ApiSetOnAir(int aux, const QString &screenKey, int mode); // 0 off, 1 on, 2 toggle
	ApiResult ApiSetScale(int aux, const QString &screenKey, const QString &mode);
	void ApiAllOff();
	ApiResult ApiSetIdentify(int aux, const QString &screenKey, int mode); // 0 off, 1 on, 2 toggle
	ApiResult ApiSetLock(int aux, const QString &screenKey, int mode);     // 0 off, 1 on, 2 toggle
	// protocol: "ndi" o "omt"; mode 0 off, 1 on, 2 toggle
	// resolution: "canvas", "monitor" oppure "1920x1080"
	ApiResult ApiSetNetworkResolution(int aux, const QString &screenKey, const QString &resolution);
	ApiResult ApiSetNetwork(int aux, const QString &screenKey, const QString &protocol, int mode);

	// ---- Snapshot: stato di tutte le uscite, salvato nella scene collection ----
	ApiResult SaveSnapshot(const QString &name); // sostituisce uno snapshot con lo stesso nome
	ApiResult RecallSnapshot(const QString &name);
	ApiResult RecallSnapshotAt(int index); // 1 = primo snapshot dell'elenco (hotkey)
	ApiResult DeleteSnapshot(const QString &name);
	ApiResult RenameSnapshot(const QString &name, const QString &newName); // mantiene la posizione

	// Identificazione di tutte le uscite non bloccate (pannello, Companion, hotkey)
	void IdentifyAll(bool on);
	bool AnyIdentifying() const;

signals:
	void StateChanged(); // emesso (con ritardo antirimbalzo) a ogni cambio di stato

public slots:
	void ScheduleStateEvent();
	void RebuildBars();
	void RefreshSources();
	void ScheduleRefresh();
	void ScheduleRebuild();

private slots:
	void OnThumbRefreshChanged(int idx);
	void UpdateDockControls();
	void AddNetworkAux();
	void RemoveNetworkAux(AuxBar *bar);
	void OnSnapshotRecallClicked();
	void OnSnapshotSaveClicked();
	void OnSnapshotDeleteClicked();
	void OnSnapshotRenameClicked();
	void OnSnapshotUpdateClicked();
	void OnScreenAdded(QScreen *s);
	void OnScreenRemoved(QScreen *s);

private:
	void SyncFromBars();
	void ClearBars();
	AuxBar *FindBar(int aux, const QString &screenKey) const;
	AuxBar *BarByKey(const QString &key) const;

	struct SnapshotEntry {
		QString source; // nome sorgente o id speciale ("" = nero)
		int scale = 0;
		bool on = false;
	};
	struct Snapshot {
		QString name;
		QMap<QString, SnapshotEntry> entries; // chiave monitor -> stato dell'uscita
	};
	int FindSnapshot(const QString &name) const;
	bool IsSnapshotActive(const Snapshot &s) const;
	void UpdateSnapshotControls();
	QScreen *MainScreen() const;

	QCheckBox *includeMain;
	QCheckBox *autoStartOnLaunch;
	QLabel *emptyLabel;
	QPushButton *addNetButton = nullptr;
	void FillSettingsMenu(QMenu *menu); // ⚙: impostazioni del pannello
	QList<int> netAuxes;                // aux solo di rete: numeri NET stabili, nell'ordine di creazione
	static QString NetKey(int n) { return QStringLiteral("net:%1").arg(n); }
	void SetupBar(AuxBar *bar);
	QVBoxLayout *barsLayout;
	std::vector<AuxBar *> bars;
	QMap<QString, QString> assignments;    // chiave monitor -> nome sorgente o id speciale
	QMap<QString, QString> names;          // chiave monitor -> nome personalizzato dell'uscita
	QMap<QString, QSize> netResolutions;   // chiave -> risoluzione di rete (0×0 canvas, -1×-1 monitor)
	QMap<QString, int> scaleModes;         // chiave monitor -> modalità scala (0=Fit, 1=Fill, 2=Stretch, 3=Center)
	QSet<QString> onKeys;                  // monitor che l'utente voleva accesi
	QSet<QString> lockedKeys;              // uscite bloccate
	QSet<QString> ndiKeys;                 // uscite con l'invio NDI attivato
	QSet<QString> omtKeys;                 // uscite con l'invio OMT attivato
	QToolButton *settingsButton = nullptr; // ⚙: impostazioni e "Identifica tutte"
	QList<Snapshot> snapshots;
	QString lastSnapshot; // ultimo snapshot richiamato o salvato
	QComboBox *snapshotCombo = nullptr;
	QPushButton *snapshotRecallButton = nullptr;
	// Menu "Gestisci": tiene la riga corta, fuori resta solo Richiama (quello che si usa in diretta)
	QPushButton *snapshotMenuButton = nullptr;
	QAction *snapshotUpdateAction = nullptr;
	QAction *snapshotRenameAction = nullptr;
	QAction *snapshotDeleteAction = nullptr;
	void UpdateSnapshotMenu();
	QComboBox *thumbRefreshCombo = nullptr;
	AuxThumbRefresh thumbRefresh = AuxThumbRefresh::Hz1; // predefinito: 1 Hz
	bool firstLoad = true;                               // primo caricamento all'avvio di OBS
	QTimer rebuildTimer;
	QTimer refreshTimer;
	QTimer stateTimer;
};
