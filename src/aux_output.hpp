#pragma once
// Una singola uscita aux: finestra senza bordi su un monitor che renderizza
// una sorgente/scena OBS scelta, Program o Preview, con modalità di scaling configurabili.
// Include anche AuxThumbnail: piccolo monitor/anteprima live integrato nel dock.

#include <QImage>
#include <QTimer>
#include <QWidget>
#include <atomic>
#include <mutex>
#include <obs.h>

class QScreen;

enum class AuxScaleMode {
	Fit = 0,     // Adatta (Letterbox / Pillarbox) - mantiene proporzioni senza tagliare
	Fill = 1,    // Riempi (Zoom / Crop) - copre tutto lo schermo tagliando gli eccessi
	Stretch = 2, // Estendi (Stretch) - deforma per occupare l'intero schermo
	Center = 3   // 1:1 Pixel (Centro) - risoluzione nativa al centro senza scala
};

// Frequenza di aggiornamento dei thumbnail (selettore unico nel dock)
enum class AuxThumbRefresh {
	Static = 0,  // si aggiorna solo quando cambia qualcosa (sorgente, scala, ridimensionamento)
	Hz1 = 1,     // 1 aggiornamento al secondo
	Hz5 = 2,     // 5 aggiornamenti al secondo
	Realtime = 3 // ogni frame di OBS
};

// Funzione di rendering condivisa per output monitor e thumbnail
void AuxRenderSource(obs_source_t *source, AuxScaleMode mode, uint32_t cx, uint32_t cy);

class AuxOutput : public QWidget {
	Q_OBJECT

	obs_display_t *display = nullptr;
	obs_source_t *source = nullptr;  // riferimento forte, protetto da mtx
	gs_texture_t *pattern = nullptr; // schermata di test (non posseduta), protetta da mtx
	AuxScaleMode scaleMode = AuxScaleMode::Fit;
	mutable std::mutex mtx;

	static void DrawCallback(void *data, uint32_t cx, uint32_t cy);
	void CreateDisplay();
	void DestroyDisplay();

protected:
	void showEvent(QShowEvent *) override;
	void hideEvent(QHideEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void keyPressEvent(QKeyEvent *) override;
	void closeEvent(QCloseEvent *) override;
	QPaintEngine *paintEngine() const override { return nullptr; }

signals:
	void dismissed(); // Esc o chiusura finestra: l'aux va spento

public:
	AuxOutput();
	~AuxOutput() override;

	void SetSource(obs_source_t *src);
	void SetScaleMode(AuxScaleMode mode);
	AuxScaleMode GetScaleMode() const;
	void ShowOnScreen(QScreen *screen);
	// Mostra la schermata di test al posto della sorgente (nullptr = torna alla sorgente).
	// La texture resta di proprietà del chiamante, che la distrugge solo dopo averla tolta.
	void SetPattern(gs_texture_t *tex);
};

// Thumbnail dinamico (live) visualizzato nel pannello Dock per ogni AUX
class AuxThumbnail : public QWidget {
	Q_OBJECT

	// Widget Qt normale: la scena viene disegnata in una piccola texture, riletta dalla GPU e
	// mostrata come immagine. Niente finestra nativa, quindi segue il pannello come ogni altro
	// elemento (spostamento, ridimensionamento, pannello fluttuante o a schede).
	// Tutto avviene sul thread dell'interfaccia.
	obs_source_t *source = nullptr;
	gs_texture_t *pattern = nullptr; // schermata di test (non posseduta)
	AuxScaleMode scaleMode = AuxScaleMode::Fit;

	AuxThumbRefresh refresh = AuxThumbRefresh::Hz1;
	QTimer periodicTimer; // impulsi periodici (1 Hz / 5 Hz / tempo reale)
	QTimer lateTimer;     // secondo scatto ritardato (transizioni in corso)
	QTimer coalesceTimer; // raggruppa più richieste ravvicinate in un solo scatto

	QImage frame;
	gs_texrender_t *texrender = nullptr;
	gs_stagesurf_t *stage = nullptr;
	uint32_t stageCx = 0, stageCy = 0;

	void Capture();
	void FreeGraphics();
	void ApplyRefreshMode();

protected:
	void showEvent(QShowEvent *) override;
	void hideEvent(QHideEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void paintEvent(QPaintEvent *) override;

public:
	explicit AuxThumbnail(QWidget *parent = nullptr);
	~AuxThumbnail() override;

	void SetSource(obs_source_t *src);
	void SetScaleMode(AuxScaleMode mode);
	void SetRefreshMode(AuxThumbRefresh mode);
	void RequestRefresh();              // ridisegna (raggruppando le richieste ravvicinate)
	void SetPattern(gs_texture_t *tex); // come AuxOutput::SetPattern
};
