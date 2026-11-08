#pragma once
// Schermata di identificazione e test per un'uscita aux: numero e nome dell'uscita,
// monitor e risoluzione, griglia, bordi, cerchio centrale e barre colore.
// L'immagine viene disegnata con Qt e caricata come texture di OBS.

#include <QImage>
#include <QSize>
#include <QString>
#include <obs.h>

// Disegna la schermata alla dimensione indicata (in pixel reali del monitor).
// title: "AUX 2"; name: nome personalizzato (può essere vuoto); info: "DELL U2723QE · 3840×2160"
QImage AuxMakeTestPattern(QSize size, const QString &title, const QString &name, const QString &info);

// Crea una texture di OBS dall'immagine (entra ed esce da sé dal contesto grafico).
gs_texture_t *AuxCreateTexture(const QImage &image);

// Distrugge una texture creata con AuxCreateTexture (nullptr ammesso).
void AuxDestroyTexture(gs_texture_t *tex);

// Disegna la texture a tutto schermo nell'area cx×cy (dentro un callback di disegno di OBS).
void AuxRenderTexture(gs_texture_t *tex, uint32_t cx, uint32_t cy);
