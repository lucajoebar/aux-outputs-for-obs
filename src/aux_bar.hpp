#pragma once
// Una barra del pannello: thumbnail, titolo, menu della sorgente, scala, identificazione,
// blocco e interruttore ON AIR di un'uscita aux (un monitor).

#include <QFrame>
#include <QPointer>
#include <QScreen>
#include <QString>
#include <obs.h>

#include "aux_net.hpp"
#include "aux_output.hpp"

#include <memory>

class QComboBox;
class QContextMenuEvent;
class QMenu;
class QToolButton;
class QLabel;
class QMouseEvent;
class QPushButton;

// Titolo della barra: nome in grassetto e dettagli in grigio, accorciati con "…" quando il
// pannello è stretto (così il titolo non allarga il pannello)
class AuxTitle : public QWidget {
public:
	explicit AuxTitle(QWidget *parent = nullptr);
	void SetText(const QString &name, const QString &info);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *) override;

private:
	QString name, info;
};

class AuxBar : public QFrame {
	Q_OBJECT
public:
	// virtualOut: aux solo di rete (NDI/OMT), senza monitor; number è allora il suo numero NET stabile
	AuxBar(QScreen *screen, const QString &key, int number, QWidget *parent = nullptr, bool virtualOut = false);
	~AuxBar() override;

	const QString &Key() const { return key; }
	bool IsVirtual() const { return isVirtual; }
	QString DefaultName() const; // "AUX n" oppure "NET n"
	QScreen *Screen() const { return screen.data(); }
	// In onda (non conta la finestra aperta solo per il test)
	bool IsOn() const { return out != nullptr && wantOn; }
	bool WantsOn() const { return wantOn; } // volontà dell'utente, anche se il monitor è assente
	QString CustomName() const { return customName; }
	void SetCustomName(const QString &n);
	void SetNumber(int n);       // posizione tra le barre (AUX 1, AUX 2…)
	void ScreenChanged();        // stesso monitor, geometria eventualmente cambiata
	QString CurrentName() const; // nome attuale ("" = nero, speciale o nome sorgente)
	AuxScaleMode CurrentScaleMode() const;
	void SetScaleMode(AuxScaleMode mode);

	void AssignByName(const QString &name);
	void RefreshSources();
	void SetOn(bool on);
	void SetThumbRefresh(AuxThumbRefresh m);
	// Schermata di identificazione e test: apre temporaneamente l'uscita se è spenta
	bool IsIdentifying() const { return identify; }
	void SetIdentify(bool on);
	// Uscita bloccata: comandi del pannello disattivati; le altre parti del plugin la saltano
	bool IsLocked() const { return locked; }
	void SetLocked(bool on);
	void Shutdown(bool immediate = true);
	void ApplyToOutput();
	bool IsProgramOrPreview() const;

	// Per il controllo remoto (API obs-websocket / Companion)
	int Number() const { return num; }
	QString DisplayName() const; // nome personalizzato oppure "AUX n"
	QString MonitorName() const;
	QString Resolution() const;
	bool MonitorPresent() const { return !screen.isNull(); }
	QString SourceId() const { return CurrentName(); }
	bool SelectSource(const QString &data); // id speciale o nome; false se non esiste

	// Uscita di rete (NDI e/o OMT): indipendente dal monitor e dall'ON AIR
	bool NetActive(AuxNet::Protocol p) const { return net->IsEnabled(p); }
	bool NetWanted(AuxNet::Protocol p) const { return p == AuxNet::Protocol::Ndi ? wantNdi : wantOmt; }
	// Accende o spegne un protocollo; "" se riuscito, altrimenti il motivo (in inglese, per l'API).
	// interactive: se la libreria manca mostra l'avviso con il link per installarla.
	QString SetNetwork(AuxNet::Protocol p, bool on, bool interactive);
	void RestoreNetwork(bool ndi, bool omt); // al caricamento: se manca il runtime resta solo il desiderio
	// Risoluzione dello stream di rete: impostazione (vedi netRes) e valore effettivo in pixel
	QSize NetResolutionSetting() const { return netRes; }
	void SetNetResolution(const QSize &setting);
	QSize NetSize() const;
	QString StreamName() const; // nome personalizzato, altrimenti "AUX n" / "NET n"

signals:
	void changed();                    // qualcosa è cambiato (sorgente, scala, nome, on/off)
	void removeRequested(AuxBar *bar); // aux di rete: l'utente vuole eliminarla

protected:
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;

private slots:
	void OnComboChanged(int idx);
	void FillMenu(QMenu *menu); // menu ⋯ e clic destro: scala, risoluzione di rete, rinomina, rimuovi
	void ChooseCustomNetResolution();
	void ApplyNetResolution();
	void OnToggled(bool on);
	void OnIdToggled(bool on);
	void OnLockToggled(bool on);
	void OnNetToggled(AuxNet::Protocol p, bool on);

private:
	void UpdateTitle();
	void Rename();
	void UpdateScreenInfo();
	void ApplyThumbSize();
	void UpdateLook(); // pulsanti, colore del bordo e abilitazione dei comandi
	void OpenOutput(); // apre la finestra sul monitor (se non è già aperta)
	void CloseOutput(bool immediate);
	void RebuildPattern(); // ridisegna la schermata di test (numero, nome o monitor cambiati)
	void StopIdentify();   // toglie la schermata di test e libera la texture
	void ShowNetMissing(AuxNet::Protocol p);

	QString key;
	bool isVirtual = false;
	QPointer<QScreen> screen;
	QFrame *thumbFrame = nullptr;
	AuxThumbnail *thumbnail = nullptr;
	AuxTitle *title = nullptr;
	QToolButton *menuButton = nullptr;
	QComboBox *combo = nullptr;
	QPushButton *toggle = nullptr;
	QPushButton *idButton = nullptr;
	QPushButton *lockButton = nullptr;
	QPushButton *ndiButton = nullptr;
	QPushButton *omtButton = nullptr;
	std::unique_ptr<AuxNetOutput> net;
	bool wantNdi = false; // desiderio dell'utente, salvato anche se il runtime NDI manca
	bool wantOmt = false;
	AuxOutput *out = nullptr;
	obs_weak_source_t *weak = nullptr;
	enum class AuxTargetType { None, Program, Preview, Source } targetType = AuxTargetType::None;
	QString targetSourceName;
	AuxScaleMode scaleMode = AuxScaleMode::Fit;
	QSize netRes{0, 0};                    // 0×0 = come il canvas, -1×-1 = come il monitor, altrimenti fissa
	gs_texture_t *netPatternTex = nullptr; // schermata di test alla risoluzione di rete, se diversa
	int num = 0;
	QString screenInfo;
	QString customName;
	bool wantOn = false;
	bool destroying = false;
	bool identify = false;
	bool openedForIdentify = false; // finestra aperta solo per il test: si richiude alla fine
	bool locked = false;
	gs_texture_t *patternTex = nullptr; // schermata di test, di proprietà della barra
	QRect shownGeometry;                // geometria del monitor quando l'uscita è stata aperta
};
