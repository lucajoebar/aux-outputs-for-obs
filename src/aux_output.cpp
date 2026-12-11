#include "aux_output.hpp"
#include "plugin-support.h"
#include "aux_pattern.hpp"

#include <QCloseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <obs-nix-platform.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstring>

void AuxRenderSource(obs_source_t *source, AuxScaleMode mode, uint32_t cx, uint32_t cy)
{
	if (!source)
		return;

	uint32_t sw = std::max(obs_source_get_width(source), 1u);
	uint32_t sh = std::max(obs_source_get_height(source), 1u);

	gs_viewport_push();
	gs_projection_push();

	switch (mode) {
	case AuxScaleMode::Fit: {
		// Letterbox / Pillarbox: scala mantenendo le proporzioni senza tagliare l'immagine
		float scale = std::min((float)cx / (float)sw, (float)cy / (float)sh);
		int w = (int)std::round((float)sw * scale);
		int h = (int)std::round((float)sh * scale);
		int x = ((int)cx - w) / 2;
		int y = ((int)cy - h) / 2;

		gs_ortho(0.0f, (float)sw, 0.0f, (float)sh, -100.0f, 100.0f);
		gs_set_viewport(x, y, w, h);
		obs_source_video_render(source);
		break;
	}
	case AuxScaleMode::Fill: {
		// Zoom / Crop: riempie completamente lo schermo mantenendo le proporzioni
		float crop_w = (float)sw;
		float crop_h = (float)sh;
		float crop_x = 0.0f;
		float crop_y = 0.0f;

		float mon_ar = (float)cx / (float)cy;
		float src_ar = (float)sw / (float)sh;

		if (mon_ar > src_ar) {
			// Monitor più largo del canvas: larghezza piena, ritaglio sopra e sotto
			crop_h = (float)sw / mon_ar;
			crop_y = ((float)sh - crop_h) / 2.0f;
		} else {
			// Monitor più alto del canvas: altezza piena, ritaglio ai lati
			crop_w = (float)sh * mon_ar;
			crop_x = ((float)sw - crop_w) / 2.0f;
		}

		gs_ortho(crop_x, crop_x + crop_w, crop_y, crop_y + crop_h, -100.0f, 100.0f);
		gs_set_viewport(0, 0, (int)cx, (int)cy);
		obs_source_video_render(source);
		break;
	}
	case AuxScaleMode::Stretch: {
		// Estendi: scala deformando per occupare l'intera area del display
		gs_ortho(0.0f, (float)sw, 0.0f, (float)sh, -100.0f, 100.0f);
		gs_set_viewport(0, 0, (int)cx, (int)cy);
		obs_source_video_render(source);
		break;
	}
	case AuxScaleMode::Center: {
		// 1:1 Pixel: nessuna scala, posizionato al centro del monitor
		int x = 0, y = 0;
		int w = (int)cx, h = (int)cy;
		float ox0 = 0.0f, ox1 = (float)sw;
		float oy0 = 0.0f, oy1 = (float)sh;

		if (cx >= sw) {
			w = (int)sw;
			x = ((int)cx - (int)sw) / 2;
		} else {
			ox0 = ((float)sw - (float)cx) / 2.0f;
			ox1 = ox0 + (float)cx;
		}

		if (cy >= sh) {
			h = (int)sh;
			y = ((int)cy - (int)sh) / 2;
		} else {
			oy0 = ((float)sh - (float)cy) / 2.0f;
			oy1 = oy0 + (float)cy;
		}

		gs_ortho(ox0, ox1, oy0, oy1, -100.0f, 100.0f);
		gs_set_viewport(x, y, w, h);
		obs_source_video_render(source);
		break;
	}
	}

	gs_projection_pop();
	gs_viewport_pop();
}

// ---------------------------------------------------------------- AuxOutput

AuxOutput::AuxOutput() : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)
{
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setCursor(Qt::BlankCursor);
	setWindowTitle(QStringLiteral("OBS Aux Output"));
}

AuxOutput::~AuxOutput()
{
	DestroyDisplay();
	SetSource(nullptr);
}

void AuxOutput::DrawCallback(void *data, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<AuxOutput *>(data);
	std::lock_guard<std::mutex> lock(self->mtx);
	if (self->pattern)
		AuxRenderTexture(self->pattern, cx, cy);
	else if (self->source)
		AuxRenderSource(self->source, self->scaleMode, cx, cy);
}

void AuxOutput::SetPattern(gs_texture_t *tex)
{
	std::lock_guard<std::mutex> lock(mtx);
	pattern = tex;
}

void AuxOutput::SetScaleMode(AuxScaleMode mode)
{
	std::lock_guard<std::mutex> lock(mtx);
	scaleMode = mode;
}

AuxScaleMode AuxOutput::GetScaleMode() const
{
	std::lock_guard<std::mutex> lock(mtx);
	return scaleMode;
}

void AuxOutput::CreateDisplay()
{
	if (display)
		return;
	qreal dpr = devicePixelRatioF();
	gs_init_data info = {};
	info.cx = (uint32_t)std::max((int)std::round(width() * dpr), 1);
	info.cy = (uint32_t)std::max((int)std::round(height() * dpr), 1);
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
#ifdef _WIN32
	info.window.hwnd = (void *)winId();
#elif defined(__APPLE__)
	info.window.view = (id)winId();
#else
	// Linux: solo X11 (su Wayland OBS non può disegnare in una finestra figlia esterna)
	if (obs_get_nix_platform() != OBS_NIX_PLATFORM_X11_EGL) {
		obs_log(LOG_WARNING, "uscita su monitor non disponibile: su Linux serve X11 (non Wayland)");
		return;
	}
	info.window.id = (uint32_t)winId();
	info.window.display = obs_get_nix_platform_display();
#endif
	display = obs_display_create(&info, 0xFF000000);
	if (display)
		obs_display_add_draw_callback(display, DrawCallback, this);
}

void AuxOutput::DestroyDisplay()
{
	if (!display)
		return;
	obs_display_remove_draw_callback(display, DrawCallback, this);
	obs_display_destroy(display);
	display = nullptr;
}

void AuxOutput::showEvent(QShowEvent *)
{
	CreateDisplay();
}

void AuxOutput::hideEvent(QHideEvent *)
{
	DestroyDisplay();
}

void AuxOutput::resizeEvent(QResizeEvent *)
{
	if (display) {
		qreal dpr = devicePixelRatioF();
		obs_display_resize(display, (uint32_t)std::max((int)std::round(width() * dpr), 1),
				   (uint32_t)std::max((int)std::round(height() * dpr), 1));
	}
}

void AuxOutput::keyPressEvent(QKeyEvent *e)
{
	if (e->key() == Qt::Key_Escape) {
		hide();
		emit dismissed();
		return;
	}
	QWidget::keyPressEvent(e);
}

void AuxOutput::closeEvent(QCloseEvent *e)
{
	e->ignore();
	hide();
	emit dismissed();
}

void AuxOutput::SetSource(obs_source_t *src)
{
	obs_source_t *ref = src ? obs_source_get_ref(src) : nullptr;
	if (ref)
		obs_source_inc_showing(ref);

	obs_source_t *old;
	{
		std::lock_guard<std::mutex> lock(mtx);
		old = source;
		source = ref;
	}
	if (old) {
		obs_source_dec_showing(old);
		obs_source_release(old);
	}
}

void AuxOutput::ShowOnScreen(QScreen *screen)
{
	if (!screen)
		return;
	create();
	if (windowHandle())
		windowHandle()->setScreen(screen);
	setGeometry(screen->geometry());
	show();
	raise();
}

// ---------------------------------------------------------------- AuxThumbnail

AuxThumbnail::AuxThumbnail(QWidget *parent) : QWidget(parent)
{
	setAttribute(Qt::WA_OpaquePaintEvent);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	connect(&periodicTimer, &QTimer::timeout, this, &AuxThumbnail::Capture);

	coalesceTimer.setSingleShot(true);
	coalesceTimer.setInterval(0);
	connect(&coalesceTimer, &QTimer::timeout, this, &AuxThumbnail::Capture);

	lateTimer.setSingleShot(true);
	lateTimer.setInterval(1200);
	connect(&lateTimer, &QTimer::timeout, this, &AuxThumbnail::Capture);
}

AuxThumbnail::~AuxThumbnail()
{
	periodicTimer.stop();
	lateTimer.stop();
	coalesceTimer.stop();
	FreeGraphics();
	SetSource(nullptr);
}

void AuxThumbnail::FreeGraphics()
{
	if (!texrender && !stage)
		return;
	obs_enter_graphics();
	if (texrender)
		gs_texrender_destroy(texrender);
	if (stage)
		gs_stagesurface_destroy(stage);
	obs_leave_graphics();
	texrender = nullptr;
	stage = nullptr;
	stageCx = stageCy = 0;
}

// Disegna la scena (o la schermata di test) in una texture e ne legge i pixel.
void AuxThumbnail::Capture()
{
	if (!isVisible() || window()->isMinimized())
		return;

	qreal dpr = devicePixelRatioF();
	uint32_t cx = (uint32_t)std::max((int)std::round(width() * dpr), 1);
	uint32_t cy = (uint32_t)std::max((int)std::round(height() * dpr), 1);

	QImage img(cx, cy, QImage::Format_RGB32);
	if (img.isNull())
		return;
	bool ok = false;

	obs_enter_graphics();
	if (!texrender)
		texrender = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	if (stage && (stageCx != cx || stageCy != cy)) {
		gs_stagesurface_destroy(stage);
		stage = nullptr;
	}
	if (!stage) {
		stage = gs_stagesurface_create(cx, cy, GS_BGRA);
		stageCx = cx;
		stageCy = cy;
	}
	if (texrender && stage) {
		gs_texrender_reset(texrender);
		if (gs_texrender_begin(texrender, cx, cy)) {
			vec4 bg;
			vec4_set(&bg, 0x18 / 255.0f, 0x18 / 255.0f, 0x18 / 255.0f, 1.0f);
			gs_clear(GS_CLEAR_COLOR, &bg, 0.0f, 0);
			gs_ortho(0.0f, (float)cx, 0.0f, (float)cy, -100.0f, 100.0f);
			gs_blend_state_push();
			gs_reset_blend_state();
			if (pattern)
				AuxRenderTexture(pattern, cx, cy);
			else if (source)
				AuxRenderSource(source, scaleMode, cx, cy);
			gs_blend_state_pop();
			gs_texrender_end(texrender);

			gs_stage_texture(stage, gs_texrender_get_texture(texrender));
			uint8_t *data = nullptr;
			uint32_t linesize = 0;
			if (gs_stagesurface_map(stage, &data, &linesize)) {
				size_t rowBytes = std::min<size_t>((size_t)cx * 4, linesize);
				for (uint32_t y = 0; y < cy; y++)
					memcpy(img.scanLine((int)y), data + (size_t)y * linesize, rowBytes);
				gs_stagesurface_unmap(stage);
				ok = true;
			}
		}
	}
	obs_leave_graphics();

	if (ok) {
		img.setDevicePixelRatio(dpr);
		frame = img;
		update();
	}
}

void AuxThumbnail::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(0x18, 0x18, 0x18));
	if (!frame.isNull()) {
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		p.drawImage(rect(),
			    frame); // se la misura è cambiata, l'immagine viene adattata finché non ne arriva una nuova
	}
}

void AuxThumbnail::showEvent(QShowEvent *)
{
	ApplyRefreshMode();
}

void AuxThumbnail::hideEvent(QHideEvent *)
{
	periodicTimer.stop();
	lateTimer.stop();
	coalesceTimer.stop();
	FreeGraphics(); // da nascosto non serve tenere risorse grafiche
}

void AuxThumbnail::resizeEvent(QResizeEvent *)
{
	RequestRefresh();
}

void AuxThumbnail::SetPattern(gs_texture_t *tex)
{
	pattern = tex;
	RequestRefresh();
}

void AuxThumbnail::SetSource(obs_source_t *src)
{
	obs_source_t *ref = src ? obs_source_get_ref(src) : nullptr;
	if (ref)
		obs_source_inc_showing(ref);

	obs_source_t *old = source;
	source = ref;
	if (old) {
		obs_source_dec_showing(old);
		obs_source_release(old);
	}
	RequestRefresh();
}

void AuxThumbnail::SetScaleMode(AuxScaleMode mode)
{
	scaleMode = mode;
	RequestRefresh();
}

void AuxThumbnail::SetRefreshMode(AuxThumbRefresh mode)
{
	refresh = mode;
	ApplyRefreshMode();
}

void AuxThumbnail::ApplyRefreshMode()
{
	periodicTimer.stop();
	lateTimer.stop();
	if (!isVisible())
		return;
	switch (refresh) {
	case AuxThumbRefresh::Realtime:
		periodicTimer.start(33); // circa 30 fps: per una miniatura basta e costa poco
		break;
	case AuxThumbRefresh::Static:
		break;
	case AuxThumbRefresh::Hz1:
		periodicTimer.start(1000);
		break;
	case AuxThumbRefresh::Hz5:
		periodicTimer.start(200);
		break;
	}
	RequestRefresh();
}

void AuxThumbnail::RequestRefresh()
{
	if (!isVisible())
		return;
	coalesceTimer.start();
	if (refresh != AuxThumbRefresh::Realtime)
		lateTimer.start(); // secondo scatto: cattura anche la fine di una transizione
}
