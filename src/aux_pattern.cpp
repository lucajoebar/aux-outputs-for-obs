#include "aux_pattern.hpp"

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPen>
#include <QRect>
#include <graphics/graphics.h>
#include <algorithm>

QImage AuxMakeTestPattern(QSize size, const QString &title, const QString &name, const QString &info)
{
	const int w = std::max(size.width(), 64);
	const int h = std::max(size.height(), 36);
	QImage img(w, h, QImage::Format_ARGB32);
	img.fill(QColor(0x20, 0x20, 0x20));

	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::TextAntialiasing, true);

	const int unit = std::max(1, std::min(w, h) / 360); // spessore delle linee proporzionale

	// Griglia 16×9 (o adattata alle proporzioni del monitor)
	p.setPen(QPen(QColor(0x45, 0x45, 0x45), unit));
	const int cols = 16;
	const int rows = std::max(4, (int)std::lround(16.0 * h / w));
	for (int i = 1; i < cols; i++)
		p.drawLine(i * w / cols, 0, i * w / cols, h);
	for (int i = 1; i < rows; i++)
		p.drawLine(0, i * h / rows, w, i * h / rows);

	// Barre colore al 75% nella fascia bassa
	const QColor bars[] = {QColor(191, 191, 191), QColor(191, 191, 0), QColor(0, 191, 191), QColor(0, 191, 0),
			       QColor(191, 0, 191),   QColor(191, 0, 0),   QColor(0, 0, 191)};
	const int barTop = h * 3 / 4;
	const int barH = h / 8;
	for (int i = 0; i < 7; i++) {
		QRect r(i * w / 7, barTop, (i + 1) * w / 7 - i * w / 7, barH);
		p.fillRect(r, bars[i]);
	}

	// Cerchio e croce centrali: rivelano deformazioni e decentramenti
	p.setPen(QPen(Qt::white, 2 * unit));
	p.setBrush(Qt::NoBrush);
	const int d = std::min(w, h) * 8 / 10;
	p.drawEllipse(QRect((w - d) / 2, (h - d) / 2, d, d));
	p.drawLine(w / 2, 0, w / 2, h);
	p.drawLine(0, h / 2, w, h / 2);

	// Bordo esterno di 1 pixel + angoli marcati: devono essere tutti visibili sul proiettore
	p.setRenderHint(QPainter::Antialiasing, false);
	p.setPen(QPen(Qt::white, 1));
	p.drawRect(0, 0, w - 1, h - 1);
	const int corner = std::min(w, h) / 12;
	p.setPen(QPen(QColor(0xf1, 0xc4, 0x0f), 4 * unit));
	p.drawLine(0, 0, corner, 0);
	p.drawLine(0, 0, 0, corner);
	p.drawLine(w - 1, 0, w - 1 - corner, 0);
	p.drawLine(w - 1, 0, w - 1, corner);
	p.drawLine(0, h - 1, corner, h - 1);
	p.drawLine(0, h - 1, 0, h - 1 - corner);
	p.drawLine(w - 1, h - 1, w - 1 - corner, h - 1);
	p.drawLine(w - 1, h - 1, w - 1, h - 1 - corner);
	p.setRenderHint(QPainter::Antialiasing, true);

	// Testi su un riquadro scuro al centro
	QFont big = p.font();
	big.setBold(true);
	big.setPixelSize(std::max(12, h / 6));
	QFont mid = p.font();
	mid.setBold(true);
	mid.setPixelSize(std::max(10, h / 14));
	QFont small = p.font();
	small.setPixelSize(std::max(8, h / 26));

	QStringList lines;
	QList<QFont> fonts;
	lines << title;
	fonts << big;
	if (!name.trimmed().isEmpty()) {
		lines << name.trimmed();
		fonts << mid;
	}
	if (!info.isEmpty()) {
		lines << info;
		fonts << small;
	}

	int boxW = 0, boxH = 0;
	QList<int> heights;
	for (int i = 0; i < lines.size(); i++) {
		QFontMetrics fm(fonts[i]);
		boxW = std::max(boxW, fm.horizontalAdvance(lines[i]));
		heights << fm.height();
		boxH += fm.height();
	}
	const int pad = std::max(8, h / 40);
	boxW = std::min(boxW + 2 * pad, w - 2 * pad);
	boxH += 2 * pad;
	QRect box((w - boxW) / 2, (h * 3 / 8) - boxH / 2, boxW, boxH);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 235));
	p.drawRoundedRect(box, pad, pad);

	int y = box.top() + pad;
	for (int i = 0; i < lines.size(); i++) {
		p.setFont(fonts[i]);
		p.setPen(i == 0 ? QColor(0xf1, 0xc4, 0x0f) : QColor(Qt::white));
		p.drawText(QRect(box.left(), y, box.width(), heights[i]), Qt::AlignCenter, lines[i]);
		y += heights[i];
	}
	p.end();
	return img;
}

gs_texture_t *AuxCreateTexture(const QImage &image)
{
	if (image.isNull())
		return nullptr;
	// ARGB32 in memoria è B,G,R,A per pixel: corrisponde a GS_BGRA; righe senza padding (4 byte per pixel)
	QImage img = image.convertToFormat(QImage::Format_ARGB32);
	const uint8_t *data = img.constBits();
	obs_enter_graphics();
	gs_texture_t *tex = gs_texture_create((uint32_t)img.width(), (uint32_t)img.height(), GS_BGRA, 1, &data, 0);
	obs_leave_graphics();
	return tex;
}

void AuxDestroyTexture(gs_texture_t *tex)
{
	if (!tex)
		return;
	obs_enter_graphics();
	gs_texture_destroy(tex);
	obs_leave_graphics();
}

void AuxRenderTexture(gs_texture_t *tex, uint32_t cx, uint32_t cy)
{
	if (!tex)
		return;
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, (float)cx, 0.0f, (float)cy, -100.0f, 100.0f);
	gs_set_viewport(0, 0, (int)cx, (int)cy);
	gs_effect_set_texture(image, tex);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(tex, 0, cx, cy);
	gs_projection_pop();
	gs_viewport_pop();
}
