#pragma once
// Dock "Aux Outputs": una barra per ogni monitor realmente disponibile.
// Le barre si ricostruiscono da sole quando i monitor cambiano.

#include <QFrame>
#include <QMap>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <vector>
#include <obs.h>

class QCheckBox;
class QComboBox;
class QLabel;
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
	QString CurrentName() const; // nome attuale della sorgente ("" = nero)

	void AssignByName(const QString &name);
	void RefreshSources();
	void SetOn(bool on) { toggle->setChecked(on); }
	void Shutdown(bool immediate = true);

private slots:
	void OnComboChanged(int idx);
	void OnToggled(bool on);

private:
	void ApplyToOutput();

	QString key;
	QPointer<QScreen> screen;
	QLabel *title;
	QComboBox *combo;
	QPushButton *toggle;
	AuxOutput *out = nullptr;
	obs_weak_source_t *weak = nullptr;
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
	void SyncFromBars(QMap<QString, bool> *wasOn);
	void ClearBars();
	QScreen *MainScreen() const;

	QCheckBox *includeMain;
	QLabel *emptyLabel;
	QVBoxLayout *barsLayout;
	std::vector<AuxBar *> bars;
	QMap<QString, QString> assignments; // chiave monitor -> nome sorgente
	QTimer rebuildTimer;
	QTimer refreshTimer;
};
