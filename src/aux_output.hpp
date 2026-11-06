#pragma once
// Una singola uscita aux: finestra senza bordi su un monitor che renderizza
// una sorgente/scena OBS scelta, Program o Preview, con modalità di scaling configurabili.
// Include anche AuxThumbnail: piccolo monitor/anteprima live integrato nel dock.

#include <QWidget>
#include <mutex>
#include <obs.h>

class QScreen;

enum class AuxScaleMode {
	Fit = 0,     // Adatta (Letterbox / Pillarbox) - mantiene proporzioni senza tagliare
	Fill = 1,    // Riempi (Zoom / Crop) - copre tutto lo schermo tagliando gli eccessi
	Stretch = 2, // Estendi (Stretch) - deforma per occupare l'intero schermo
	Center = 3   // 1:1 Pixel (Centro) - risoluzione nativa al centro senza scala
};

// Funzione di rendering condivisa per output monitor e thumbnail
void AuxRenderSource(obs_source_t *source, AuxScaleMode mode, uint32_t cx, uint32_t cy);

class AuxOutput : public QWidget {
	Q_OBJECT

	obs_display_t *display = nullptr;
	obs_source_t *source = nullptr; // riferimento forte, protetto da mtx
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
};

// Thumbnail dinamico (live) visualizzato nel pannello Dock per ogni AUX
class AuxThumbnail : public QWidget {
	Q_OBJECT

	obs_display_t *display = nullptr;
	obs_source_t *source = nullptr;
	AuxScaleMode scaleMode = AuxScaleMode::Fit;
	mutable std::mutex mtx;

	static void DrawCallback(void *data, uint32_t cx, uint32_t cy);
	void CreateDisplay();
	void DestroyDisplay();

protected:
	void showEvent(QShowEvent *) override;
	void hideEvent(QHideEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	QPaintEngine *paintEngine() const override { return nullptr; }

public:
	explicit AuxThumbnail(QWidget *parent = nullptr);
	~AuxThumbnail() override;

	void SetSource(obs_source_t *src);
	void SetScaleMode(AuxScaleMode mode);
};
