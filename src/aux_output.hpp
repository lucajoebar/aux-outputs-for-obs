#pragma once
// Una singola uscita aux: finestra senza bordi su un monitor che renderizza
// una sorgente/scena OBS scelta, indipendente da Program/Preview.

#include <QWidget>
#include <mutex>
#include <obs.h>

class QScreen;

class AuxOutput : public QWidget {
	Q_OBJECT

	obs_display_t *display = nullptr;
	obs_source_t *source = nullptr; // riferimento forte, protetto da mtx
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

	// nullptr = nero. Tiene "viva" la sorgente anche fuori da Program.
	void SetSource(obs_source_t *src);
	void ShowOnScreen(QScreen *screen);
};
