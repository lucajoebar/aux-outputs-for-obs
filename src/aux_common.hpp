#pragma once
// Elementi condivisi da barra, pannello e API di controllo remoto.

#include <QList>
#include <QPair>
#include <QString>

// Testo localizzato dai file data/locale/*.ini (lingua di OBS, con ripiego su en-US)
QString Tr(const char *key);

// Identificatori speciali delle voci "Program" e "Preview" nel menu delle sorgenti
inline constexpr const char *kSpecialProgram = "__OBS_PROGRAM__";
inline constexpr const char *kSpecialPreview = "__OBS_PREVIEW__";

using SourceList = QList<QPair<QString, bool>>; // nome, è una scena

// Scene (gruppi esclusi) e fonti con video, ciascun elenco ordinato per nome.
void EnumerateSources(SourceList &scenes, SourceList &inputs);
