#include "aux_output.hpp"
#include "aux_pattern.hpp"

#include <QCloseEvent>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>
#include <graphics/graphics.h>
#include <algorithm>
#include <cmath>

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
#error "Linux: da implementare (X11/Wayland)"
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
		obs_display_resize(display,
				   (uint32_t)std::max((int)std::round(width() * dpr), 1),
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
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_StaticContents);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	connect(&periodicTimer, &QTimer::timeout, this, &AuxThumbnail::Pulse);

	// Dopo un impulso il display resta acceso finché non ha disegnato almeno un
	// frame, poi viene spento: l'ultima immagine presentata resta visibile.
	settleTimer.setInterval(40);
	connect(&settleTimer, &QTimer::timeout, this, [this]() {
		if (!display) {
			settleTimer.stop();
			return;
		}
		if (drawn.load() || ++settleTries > 25) {
			settleTimer.stop();
			if (refresh != AuxThumbRefresh::Realtime)
				obs_display_set_enabled(display, false);
		}
	});

	lateTimer.setSingleShot(true);
	lateTimer.setInterval(1200);
	connect(&lateTimer, &QTimer::timeout, this, [this]() { Pulse(); });
}

AuxThumbnail::~AuxThumbnail()
{
	DestroyDisplay();
	SetSource(nullptr);
}

void AuxThumbnail::DrawCallback(void *data, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<AuxThumbnail *>(data);
	std::lock_guard<std::mutex> lock(self->mtx);
	if (self->pattern)
		AuxRenderTexture(self->pattern, cx, cy);
	else if (self->source)
		AuxRenderSource(self->source, self->scaleMode, cx, cy);
	self->drawn.store(true);
}

void AuxThumbnail::SetPattern(gs_texture_t *tex)
{
	{
		std::lock_guard<std::mutex> lock(mtx);
		pattern = tex;
	}
	RequestRefresh();
}

void AuxThumbnail::CreateDisplay()
{
	if (display || !isVisible())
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
#error "Linux: da implementare (X11/Wayland)"
#endif
	display = obs_display_create(&info, 0xFF181818);
	if (display) {
		obs_display_add_draw_callback(display, DrawCallback, this);
		ApplyRefreshMode();
	}
}

void AuxThumbnail::DestroyDisplay()
{
	periodicTimer.stop();
	settleTimer.stop();
	lateTimer.stop();
	if (!display)
		return;
	obs_display_remove_draw_callback(display, DrawCallback, this);
	obs_display_destroy(display);
	display = nullptr;
}

void AuxThumbnail::showEvent(QShowEvent *)
{
	CreateDisplay();
}

void AuxThumbnail::hideEvent(QHideEvent *)
{
	DestroyDisplay();
}

void AuxThumbnail::resizeEvent(QResizeEvent *)
{
	if (display) {
		qreal dpr = devicePixelRatioF();
		obs_display_resize(display,
				   (uint32_t)std::max((int)std::round(width() * dpr), 1),
				   (uint32_t)std::max((int)std::round(height() * dpr), 1));
		RequestRefresh(); // il ridimensionamento svuota l'immagine
	}
}

void AuxThumbnail::SetSource(obs_source_t *src)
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
	RequestRefresh();
}

void AuxThumbnail::SetScaleMode(AuxScaleMode mode)
{
	{
		std::lock_guard<std::mutex> lock(mtx);
		scaleMode = mode;
	}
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
	settleTimer.stop();
	lateTimer.stop();
	if (!display)
		return;
	switch (refresh) {
	case AuxThumbRefresh::Realtime:
		obs_display_set_enabled(display, true);
		break;
	case AuxThumbRefresh::Static:
		RequestRefresh();
		break;
	case AuxThumbRefresh::Hz1:
		periodicTimer.start(1000);
		RequestRefresh();
		break;
	case AuxThumbRefresh::Hz5:
		periodicTimer.start(200);
		RequestRefresh();
		break;
	}
}

// Accende il display per il tempo di un frame, poi lo spegne (vedi settleTimer).
void AuxThumbnail::Pulse()
{
	if (!display || refresh == AuxThumbRefresh::Realtime)
		return;
	drawn.store(false);
	settleTries = 0;
	obs_display_set_enabled(display, true);
	settleTimer.start();
}

void AuxThumbnail::RequestRefresh()
{
	if (!display || refresh == AuxThumbRefresh::Realtime)
		return;
	Pulse();
	lateTimer.start(); // secondo impulso: cattura anche la fine di una transizione
}
