#include "aux_dock.hpp"
#include "aux_output.hpp"

#include <obs-frontend-api.h>
#include <util/base.h>

#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPair>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

// ---------------------------------------------------------------- AuxBar

AuxBar::AuxBar(QScreen *s, const QString &k, int number, QWidget *parent)
	: QFrame(parent), key(k), screen(s)
{
	setFrameShape(QFrame::StyledPanel);

	auto *lay = new QVBoxLayout(this);
	title = new QLabel(this);
	if (s) {
		qreal dpr = s->devicePixelRatio();
		title->setText(QStringLiteral("AUX %1  ·  %2  (%3×%4)")
				       .arg(number)
				       .arg(s->name())
				       .arg(int(s->size().width() * dpr))
				       .arg(int(s->size().height() * dpr)));
	}
	QFont f = title->font();
	f.setBold(true);
	title->setFont(f);
	lay->addWidget(title);

	auto *row = new QHBoxLayout;
	combo = new QComboBox(this);
	combo->setMinimumHeight(36);
	combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	toggle = new QPushButton(QStringLiteral("OFF"), this);
	toggle->setCheckable(true);
	toggle->setMinimumSize(90, 36);
	toggle->setStyleSheet(QStringLiteral(
		"QPushButton:checked { background:#c0392b; color:white; font-weight:bold; }"));
	row->addWidget(combo, 1);
	row->addWidget(toggle);
	lay->addLayout(row);

	connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &AuxBar::OnComboChanged);
	connect(toggle, &QPushButton::toggled, this, &AuxBar::OnToggled);
}

AuxBar::~AuxBar()
{
	Shutdown(true);
	if (weak)
		obs_weak_source_release(weak);
}

QString AuxBar::CurrentName() const
{
	QString name;
	if (weak) {
		obs_source_t *s = obs_weak_source_get_source(weak);
		if (s && !obs_source_removed(s))
			name = QString::fromUtf8(obs_source_get_name(s));
		obs_source_release(s);
	}
	return name;
}

void AuxBar::AssignByName(const QString &name)
{
	if (weak) {
		obs_weak_source_release(weak);
		weak = nullptr;
	}
	if (!name.isEmpty()) {
		obs_source_t *s = obs_get_source_by_name(name.toUtf8().constData());
		if (s) {
			weak = obs_source_get_weak_source(s);
			obs_source_release(s);
		}
	}
	ApplyToOutput();
}

void AuxBar::ApplyToOutput()
{
	if (!out)
		return;
	obs_source_t *s = weak ? obs_weak_source_get_source(weak) : nullptr;
	out->SetSource(s);
	obs_source_release(s);
}

typedef QList<QPair<QString, bool>> SourceList; // nome, èScena

static bool EnumSceneCb(void *p, obs_source_t *s)
{
	if (!obs_source_removed(s) && !obs_source_is_group(s))
		static_cast<SourceList *>(p)->append(
			qMakePair(QString::fromUtf8(obs_source_get_name(s)), true));
	return true;
}

static bool EnumInputCb(void *p, obs_source_t *s)
{
	if (obs_source_removed(s))
		return true;
	if (!(obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO))
		return true;
	static_cast<SourceList *>(p)->append(
		qMakePair(QString::fromUtf8(obs_source_get_name(s)), false));
	return true;
}

void AuxBar::RefreshSources()
{
	// Se la sorgente assegnata non esiste più, torna a nero.
	QString curName;
	if (weak) {
		obs_source_t *cur = obs_weak_source_get_source(weak);
		if (cur && !obs_source_removed(cur)) {
			curName = QString::fromUtf8(obs_source_get_name(cur));
		} else {
			obs_weak_source_release(weak);
			weak = nullptr;
			ApplyToOutput();
		}
		obs_source_release(cur);
	}

	SourceList scenes, inputs;
	obs_enum_scenes(EnumSceneCb, &scenes);
	obs_enum_sources(EnumInputCb, &inputs);
	auto byName = [](const QPair<QString, bool> &a,
			 const QPair<QString, bool> &b) {
		return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
	};
	std::sort(scenes.begin(), scenes.end(), byName);
	std::sort(inputs.begin(), inputs.end(), byName);

	QSignalBlocker blocker(combo);
	combo->clear();
	combo->addItem(QStringLiteral("— Nero —"), QString());
	for (const auto &e : scenes)
		combo->addItem(QStringLiteral("[Scena] ") + e.first, e.first);
	for (const auto &e : inputs)
		combo->addItem(QStringLiteral("[Fonte] ") + e.first, e.first);

	int idx = combo->findData(curName);
	combo->setCurrentIndex(idx < 0 ? 0 : idx);
}

void AuxBar::OnComboChanged(int idx)
{
	if (idx < 0)
		return;
	AssignByName(combo->itemData(idx).toString());
}

void AuxBar::OnToggled(bool on)
{
	if (on) {
		if (!screen) {
			QSignalBlocker b(toggle);
			toggle->setChecked(false);
			return;
		}
		if (out)
			return;
		out = new AuxOutput();
		connect(out, &AuxOutput::dismissed, this,
			[this]() { Shutdown(false); });
		ApplyToOutput();
		out->ShowOnScreen(screen);
		toggle->setText(QStringLiteral("ON AIR"));
	} else {
		Shutdown(true);
	}
}

void AuxBar::SetOn(bool on)
{
	toggle->setChecked(on);
}

void AuxBar::Shutdown(bool immediate)
{
	if (out) {
		AuxOutput *o = out;
		out = nullptr;
		o->disconnect(this);
		o->SetSource(nullptr);
		o->hide();
		if (immediate)
			delete o;
		else
			o->deleteLater(); // chiamato dentro un evento della finestra
	}
	QSignalBlocker b(toggle);
	toggle->setChecked(false);
	toggle->setText(QStringLiteral("OFF"));
}

// ---------------------------------------------------------------- AuxDock

static void OnSourceSignal(void *p, calldata_t *)
{
	QMetaObject::invokeMethod(static_cast<AuxDock *>(p), "ScheduleRefresh",
				  Qt::QueuedConnection);
}

static const char *kSignals[] = {"source_create", "source_destroy",
				 "source_remove", "source_rename"};

AuxDock::AuxDock(QWidget *parent) : QWidget(parent)
{
	auto *lay = new QVBoxLayout(this);
	includeMain = new QCheckBox(
		QStringLiteral("Includi il monitor su cui si trova OBS"), this);
	lay->addWidget(includeMain);

	barsLayout = new QVBoxLayout;
	lay->addLayout(barsLayout);

	emptyLabel = new QLabel(
		QStringLiteral("Nessun monitor disponibile per le uscite aux."),
		this);
	lay->addWidget(emptyLabel);
	lay->addStretch(1);

	rebuildTimer.setSingleShot(true);
	rebuildTimer.setInterval(500); // aspetta che la configurazione monitor si assesti
	connect(&rebuildTimer, &QTimer::timeout, this, &AuxDock::RebuildBars);
	refreshTimer.setSingleShot(true);
	refreshTimer.setInterval(150);
	connect(&refreshTimer, &QTimer::timeout, this,
		&AuxDock::RefreshSources);

	connect(includeMain, &QCheckBox::toggled, this, &AuxDock::RebuildBars);
	connect(qGuiApp, &QGuiApplication::screenAdded, this,
		&AuxDock::OnScreenAdded);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this,
		&AuxDock::OnScreenRemoved);
	for (QScreen *s : QGuiApplication::screens())
		connect(s, &QScreen::geometryChanged, this,
			&AuxDock::ScheduleRebuild);

	if (signal_handler_t *sh = obs_get_signal_handler())
		for (const char *name : kSignals)
			signal_handler_connect(sh, name, OnSourceSignal, this);

	RebuildBars();
}

AuxDock::~AuxDock()
{
	if (signal_handler_t *sh = obs_get_signal_handler())
		for (const char *name : kSignals)
			signal_handler_disconnect(sh, name, OnSourceSignal, this);
	ShutdownAll();
}

QScreen *AuxDock::MainScreen() const
{
	auto *w = static_cast<QWidget *>(obs_frontend_get_main_window());
	QScreen *s = w ? w->screen() : nullptr;
	return s ? s : QGuiApplication::primaryScreen();
}

void AuxDock::ScheduleRefresh()
{
	refreshTimer.start();
}

void AuxDock::ScheduleRebuild()
{
	rebuildTimer.start();
}

void AuxDock::OnScreenAdded(QScreen *s)
{
	connect(s, &QScreen::geometryChanged, this, &AuxDock::ScheduleRebuild);
	ScheduleRebuild();
}

void AuxDock::OnScreenRemoved(QScreen *s)
{
	// Spegni subito le uscite agganciate al monitor scomparso.
	for (AuxBar *b : bars)
		if (b->Screen() == s)
			b->Shutdown(true);
	ScheduleRebuild();
}

void AuxDock::RefreshSources()
{
	for (AuxBar *b : bars)
		b->RefreshSources();
}

void AuxDock::ShutdownAll()
{
	for (AuxBar *b : bars)
		b->Shutdown(true);
}

void AuxDock::SyncFromBars(QMap<QString, bool> *wasOn)
{
	for (AuxBar *b : bars) {
		QString n = b->CurrentName();
		if (n.isEmpty())
			assignments.remove(b->Key());
		else
			assignments[b->Key()] = n;
		if (wasOn)
			(*wasOn)[b->Key()] = b->IsOn();
	}
}

void AuxDock::ClearBars()
{
	for (AuxBar *b : bars) {
		b->Shutdown(true);
		barsLayout->removeWidget(b);
		delete b;
	}
	bars.clear();
}

void AuxDock::RebuildBars()
{
	QMap<QString, bool> wasOn;
	SyncFromBars(&wasOn);
	ClearBars();

	QScreen *mainScreen = MainScreen();
	QList<QScreen *> screens = QGuiApplication::screens();
	std::sort(screens.begin(), screens.end(), [](QScreen *a, QScreen *b) {
		QRect ga = a->geometry(), gb = b->geometry();
		return ga.x() != gb.x() ? ga.x() < gb.x() : ga.y() < gb.y();
	});

	QMap<QString, int> dup;
	int number = 0;
	for (QScreen *s : screens) {
		QString base = s->name() + QStringLiteral("|") + s->serialNumber();
		int n = dup[base]++;
		QString key = n ? base + QStringLiteral("#") + QString::number(n) : base;

		if (s == mainScreen && !includeMain->isChecked())
			continue;

		auto *bar = new AuxBar(s, key, ++number, this);
		barsLayout->addWidget(bar);
		bars.push_back(bar);
		bar->AssignByName(assignments.value(key));
		bar->RefreshSources();
		if (wasOn.value(key, false))
			bar->SetOn(true);
	}
	emptyLabel->setVisible(bars.empty());
}

void AuxDock::Save(obs_data_t *data)
{
	SyncFromBars(nullptr);
	obs_data_array_t *arr = obs_data_array_create();
	for (auto it = assignments.constBegin(); it != assignments.constEnd(); ++it) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "screen", it.key().toUtf8().constData());
		obs_data_set_string(item, "source", it.value().toUtf8().constData());
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "aux_outputs", arr);
	obs_data_array_release(arr);
	obs_data_set_bool(data, "aux_include_main", includeMain->isChecked());
}

void AuxDock::Load(obs_data_t *data)
{
	ClearBars(); // niente sync: i dati vecchi appartengono alla collezione precedente
	assignments.clear();

	obs_data_array_t *arr = obs_data_get_array(data, "aux_outputs");
	if (arr) {
		size_t cnt = obs_data_array_count(arr);
		for (size_t i = 0; i < cnt; i++) {
			obs_data_t *item = obs_data_array_item(arr, i);
			QString k = QString::fromUtf8(obs_data_get_string(item, "screen"));
			QString s = QString::fromUtf8(obs_data_get_string(item, "source"));
			if (!k.isEmpty() && !s.isEmpty())
				assignments[k] = s;
			obs_data_release(item);
		}
		obs_data_array_release(arr);
	}
	{
		QSignalBlocker b(includeMain);
		includeMain->setChecked(obs_data_get_bool(data, "aux_include_main"));
	}
	RebuildBars();
}
