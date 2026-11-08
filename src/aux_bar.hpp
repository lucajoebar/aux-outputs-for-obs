#pragma once
// Una barra del pannello: thumbnail, titolo, menu della sorgente, scala e interruttore ON AIR
// di un'uscita aux (un monitor).

#include <QFrame>
#include <QPointer>
#include <QScreen>
#include <QString>
#include <obs.h>

#include "aux_output.hpp"

class QComboBox;
class QLabel;
class QMouseEvent;
class QPushButton;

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
	void SetNumber(int n); // posizione tra le barre (AUX 1, AUX 2…)
	void ScreenChanged();  // stesso monitor, geometria eventualmente cambiata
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

	// Per il controllo remoto (API obs-websocket / Companion)
	int Number() const { return num; }
	QString DisplayName() const;  // nome personalizzato oppure "AUX n"
	QString MonitorName() const;
	QString Resolution() const;
	bool MonitorPresent() const { return !screen.isNull(); }
	QString SourceId() const { return CurrentName(); }
	bool SelectSource(const QString &data); // id speciale o nome; false se non esiste

signals:
	void changed(); // qualcosa è cambiato (sorgente, scala, nome, on/off)

protected:
	void mouseDoubleClickEvent(QMouseEvent *e) override;

private slots:
	void OnComboChanged(int idx);
	void OnScaleChanged(int idx);
	void OnToggled(bool on);

private:
	void UpdateTitle();
	void UpdateScreenInfo();
	void ApplyThumbSize();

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
	bool destroying = false;
	QRect shownGeometry; // geometria del monitor quando l'uscita è stata aperta
};
