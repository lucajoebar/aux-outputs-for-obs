#include "aux_output.hpp"

#include <QCloseEvent>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>
#include <graphics/graphics.h>
#include <algorithm>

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
	if (!self->source)
		return;

	uint32_t sw = std::max(obs_source_get_width(self->source), 1u);
	uint32_t sh = std::max(obs_source_get_height(self->source), 1u);

	// letterbox: mantiene le proporzioni
	float scale = std::min((float)cx / sw, (float)cy / sh);
	int w = (int)(sw * scale), h = (int)(sh * scale);
	int x = ((int)cx - w) / 2, y = ((int)cy - h) / 2;

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, (float)sw, 0.0f, (float)sh, -100.0f, 100.0f);
	gs_set_viewport(x, y, w, h);
	obs_source_video_render(self->source);
	gs_projection_pop();
	gs_viewport_pop();
}

void AuxOutput::CreateDisplay()
{
	if (display)
		return;
	qreal dpr = devicePixelRatioF();
	gs_init_data info = {};
	info.cx = (uint32_t)(width() * dpr);
	info.cy = (uint32_t)(height() * dpr);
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
		obs_display_resize(display, (uint32_t)(width() * dpr),
				   (uint32_t)(height() * dpr));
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

// Finestra senza bordi + geometria del monitor (NON showFullScreen():
// su macOS evita problemi con gli Spaces).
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
