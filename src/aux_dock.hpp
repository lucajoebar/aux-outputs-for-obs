#pragma once
// Dock "Aux Outputs": una barra per ogni monitor realmente disponibile.
// Supporta Preview, Program, Scene e Fonti indipendenti, thumbnail dinamico, scaling e auto-avvio.

#include <QFrame>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <vector>
#include <obs.h>

#include "aux_output.hpp"

class QCheckBox;
class QComboBox;
class QLabel;
class QMouseEvent;
class QPushButton;
class QScreen;
class QVBoxLayout;

class AuxBar : public QFrame {
	Q_OBJECT
public:
	AuxBar(QScreen *screen, const QString &key, int number,
	       QWidget *parent = nullptr);
	~AuxBar() override;

	const QString &Key() const { return key; }
	QScreen *Screen() const { return screen.data(); }
	bool IsOn() const { return out != nullptr; }
	bool WantsOn() const { return wantOn; } // volontà dell'utente, anche se il monitor è assente
	QString CustomName() const { return customName; }
	void SetCustomName(const QString &n);
	QString CurrentName() const; // nome attuale ("" = nero, speciale o nome sorgente)
	AuxScaleMode CurrentScaleMode() const;
	void SetScaleMode(AuxScaleMode mode);

	void AssignByName(const QString &name);
	void RefreshSources();
	void SetOn(bool on);
	void SetThumbRefresh(AuxThumbRefresh m);
	void Shutdown(bool immediate = true);
	void ApplyToOutput();
	bool IsProgramOrPreview() const;

protected:
	void mouseDoubleClickEvent(QMouseEvent *e) override;

private slots:
	void OnComboChanged(int idx);
	void OnScaleChanged(int idx);
	void OnToggled(bool on);

private:
	void UpdateTitle();

	QString key;
	QPointer<QScreen> screen;
	QFrame *thumbFrame = nullptr;
	AuxThumbnail *thumbnail = nullptr;
	QLabel *title = nullptr;
	QComboBox *combo = nullptr;
	QComboBox *scaleCombo = nullptr;
	QPushButton *toggle = nullptr;
	AuxOutput *out = nullptr;
	obs_weak_source_t *weak = nullptr;
	enum class AuxTargetType {
		None,
		Program,
		Preview,
		Source
	} targetType = AuxTargetType::None;
	QString targetSourceName;
	AuxScaleMode scaleMode = AuxScaleMode::Fit;
	int num = 0;
	QString screenInfo;
	QString customName;
	bool wantOn = false;
};

class AuxDock : public QWidget {
	Q_OBJECT
public:
	struct AuxOutputState {
		QString key;
		QString name;
		QString source;
		QString sourceLabel;
		bool on = false;
		int scaleMode = int(AuxScaleMode::Fit);
	};

	explicit AuxDock(QWidget *parent = nullptr);
	~AuxDock() override;

	void Save(obs_data_t *data);
	void Load(obs_data_t *data);
	void ShutdownAll();
	void UpdateProgramPreview();
	std::vector<AuxOutputState> CollectAuxOutputStates() const;
	bool SetOutputSourceByKey(const QString &key, const QString &sourceName);
	bool SetOutputScaleByKey(const QString &key, int scaleMode);
	bool SetOutputStateByKey(const QString &key, bool on);

public slots:
	void RebuildBars();
	void RefreshSources();
	void ScheduleRefresh();
	void ScheduleRebuild();

private slots:
	void OnThumbRefreshChanged(int idx);
	void OnScreenAdded(QScreen *s);
	void OnScreenRemoved(QScreen *s);

private:
	void SyncFromBars();
	void ClearBars();
	QScreen *MainScreen() const;

	QCheckBox *includeMain;
	QCheckBox *autoStartOnLaunch;
	QLabel *emptyLabel;
	QVBoxLayout *barsLayout;
	std::vector<AuxBar *> bars;
	QMap<QString, QString> assignments; // chiave monitor -> nome sorgente o id speciale
	QMap<QString, QString> names;       // chiave monitor -> nome personalizzato dell'uscita
	QMap<QString, int> scaleModes;      // chiave monitor -> modalità scala (0=Fit, 1=Fill, 2=Stretch, 3=Center)
	QSet<QString> onKeys;               // monitor che l'utente voleva accesi
	QComboBox *thumbRefreshCombo = nullptr;
	AuxThumbRefresh thumbRefresh = AuxThumbRefresh::Hz1; // predefinito: 1 Hz
	bool firstLoad = true;              // primo caricamento all'avvio di OBS
	QTimer rebuildTimer;
	QTimer refreshTimer;
};
