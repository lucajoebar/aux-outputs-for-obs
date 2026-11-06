#pragma once
// Dock "Aux Outputs": una barra per ogni monitor realmente disponibile.
// Le barre si ricostruiscono da sole quando i monitor cambiano.

#include <QFrame>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <vector>
#include <obs.h>

class QCheckBox;
class QComboBox;
class QLabel;
class QMouseEvent;
class QPushButton;
class QScreen;
class QVBoxLayout;
class AuxOutput;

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
	QString CurrentName() const; // nome attuale della sorgente ("" = nero)

	void AssignByName(const QString &name);
	void RefreshSources();
	void SetOn(bool on);
	void Shutdown(bool immediate = true);

protected:
	void mouseDoubleClickEvent(QMouseEvent *e) override;

private slots:
	void OnComboChanged(int idx);
	void OnToggled(bool on);

private:
	void ApplyToOutput();
	void UpdateTitle();

	QString key;
	QPointer<QScreen> screen;
	QLabel *title;
	QComboBox *combo;
	QPushButton *toggle;
	AuxOutput *out = nullptr;
	obs_weak_source_t *weak = nullptr;
	int num = 0;
	QString screenInfo;
	QString customName;
	bool wantOn = false;
};

class AuxDock : public QWidget {
	Q_OBJECT
public:
	explicit AuxDock(QWidget *parent = nullptr);
	~AuxDock() override;

	void Save(obs_data_t *data);
	void Load(obs_data_t *data);
	void ShutdownAll();

public slots:
	void RebuildBars();
	void RefreshSources();
	void ScheduleRefresh();
	void ScheduleRebuild();

private slots:
	void OnScreenAdded(QScreen *s);
	void OnScreenRemoved(QScreen *s);

private:
	void SyncFromBars();
	void ClearBars();
	QScreen *MainScreen() const;

	QCheckBox *includeMain;
	QLabel *emptyLabel;
	QVBoxLayout *barsLayout;
	std::vector<AuxBar *> bars;
	QMap<QString, QString> assignments; // chiave monitor -> nome sorgente
	QMap<QString, QString> names;       // chiave monitor -> nome personalizzato dell'uscita
	QSet<QString> onKeys;               // monitor che l'utente voleva accesi
	bool firstLoad = true;              // al primo caricamento (avvio OBS) non riaccende
	QTimer rebuildTimer;
	QTimer refreshTimer;
};
