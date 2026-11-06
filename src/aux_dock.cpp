#include "aux_dock.hpp"
#include "aux_output.hpp"

#include <obs-frontend-api.h>
#include <util/base.h>

#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMouseEvent>
#include <QLabel>
#include <QPair>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

static const char *kSpecialProgram = "__OBS_PROGRAM__";
static const char *kSpecialPreview = "__OBS_PREVIEW__";

// ---------------------------------------------------------------- AuxBar

AuxBar::AuxBar(QScreen *s, const QString &k, int number, QWidget *parent)
	: QFrame(parent), key(k), screen(s)
{
	setFrameShape(QFrame::StyledPanel);

	auto *mainRow = new QHBoxLayout(this);
	mainRow->setContentsMargins(8, 8, 8, 8);
	mainRow->setSpacing(12);

	// Contenitore per il thumbnail con bordo tally (Rosso = ON AIR, Grigio = OFF)
	thumbFrame = new QFrame(this);
	thumbFrame->setObjectName(QStringLiteral("thumbFrame"));
	thumbFrame->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	thumbFrame->setStyleSheet(QStringLiteral(
		"QFrame#thumbFrame { border: 2px solid #444444; border-radius: 4px; background: #111111; }"));
	thumbFrame->setToolTip(QStringLiteral("Monitor AUX live (Standby)"));

	auto *thumbLayout = new QVBoxLayout(thumbFrame);
	thumbLayout->setContentsMargins(2, 2, 2, 2);
	thumbLayout->setSpacing(0);

	thumbnail = new AuxThumbnail(thumbFrame);

	// Dimensioni del thumbnail proporzionate all'aspect ratio reale del monitor
	int maxW = 112;
	int maxH = 63;
	int tw = maxW;
	int th = maxH;
	if (s) {
		qreal mw = s->size().width();
		qreal mh = s->size().height();
		if (mw > 0 && mh > 0) {
			float ar = (float)mw / (float)mh;
			if (ar > (float)maxW / (float)maxH) {
				tw = maxW;
				th = std::max((int)std::round((float)maxW / ar), 36);
			} else {
				th = maxH;
				tw = std::max((int)std::round((float)maxH * ar), 36);
			}
		}
	}
	thumbnail->setFixedSize(tw, th);
	thumbLayout->addWidget(thumbnail);
	mainRow->addWidget(thumbFrame);

	auto *rightLay = new QVBoxLayout;
	rightLay->setSpacing(6);

	num = number;
	title = new QLabel(this);
	if (s) {
		qreal dpr = s->devicePixelRatio();
		screenInfo = QStringLiteral("%1  (%2×%3)")
				     .arg(s->name())
				     .arg(int(s->size().width() * dpr))
				     .arg(int(s->size().height() * dpr));
	}
	UpdateTitle();
	QFont f = title->font();
	f.setBold(true);
	title->setFont(f);
	rightLay->addWidget(title);

	auto *row = new QHBoxLayout;
	combo = new QComboBox(this);
	combo->setMinimumHeight(34);
	combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

	scaleCombo = new QComboBox(this);
	scaleCombo->setMinimumHeight(34);
	scaleCombo->setMinimumWidth(115);
	scaleCombo->addItem(QStringLiteral("Adatta (Fit)"), int(AuxScaleMode::Fit));
	scaleCombo->addItem(QStringLiteral("Riempi (Fill)"), int(AuxScaleMode::Fill));
	scaleCombo->addItem(QStringLiteral("Estendi (Stretch)"), int(AuxScaleMode::Stretch));
	scaleCombo->addItem(QStringLiteral("1:1 Centro"), int(AuxScaleMode::Center));
	scaleCombo->setToolTip(QStringLiteral("Regola di scaling quando la risoluzione del monitor differisce dal Canvas"));

	toggle = new QPushButton(QStringLiteral("OFF"), this);
	toggle->setCheckable(true);
	toggle->setMinimumSize(85, 34);
	toggle->setStyleSheet(QStringLiteral(
		"QPushButton:checked { background:#c0392b; color:white; font-weight:bold; }"));

	row->addWidget(combo, 1);
	row->addWidget(scaleCombo);
	row->addWidget(toggle);
	rightLay->addLayout(row);

	mainRow->addLayout(rightLay, 1);

	connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &AuxBar::OnComboChanged);
	connect(scaleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &AuxBar::OnScaleChanged);
	connect(toggle, &QPushButton::toggled, this, &AuxBar::OnToggled);
}

void AuxBar::UpdateTitle()
{
	QString name = customName.isEmpty() ? QStringLiteral("AUX %1").arg(num) : customName;
	title->setText(name + QStringLiteral("  ·  ") + screenInfo);
	title->setToolTip(QStringLiteral("Doppio clic per rinominare l'uscita"));
}

void AuxBar::SetCustomName(const QString &n)
{
	customName = n.trimmed();
	UpdateTitle();
}

void AuxBar::mouseDoubleClickEvent(QMouseEvent *e)
{
	QString standard = QStringLiteral("AUX %1").arg(num);
	bool ok = false;
	QString text = QInputDialog::getText(
		this, QStringLiteral("Rinomina uscita"),
		QStringLiteral("Nome (vuoto = predefinito):"), QLineEdit::Normal,
		customName.isEmpty() ? standard : customName, &ok);
	if (ok)
		SetCustomName(text.trimmed() == standard ? QString() : text);
	QFrame::mouseDoubleClickEvent(e);
}

AuxBar::~AuxBar()
{
	Shutdown(true);
	if (thumbnail)
		thumbnail->SetSource(nullptr);
	if (weak)
		obs_weak_source_release(weak);
}

QString AuxBar::CurrentName() const
{
	if (targetType == AuxTargetType::Program)
		return QString::fromLatin1(kSpecialProgram);
	if (targetType == AuxTargetType::Preview)
		return QString::fromLatin1(kSpecialPreview);
	if (targetType == AuxTargetType::Source && weak) {
		obs_source_t *s = obs_weak_source_get_source(weak);
		QString name;
		if (s && !obs_source_removed(s))
			name = QString::fromUtf8(obs_source_get_name(s));
		obs_source_release(s);
		return name;
	}
	return QString();
}

AuxScaleMode AuxBar::CurrentScaleMode() const
{
	return scaleMode;
}

void AuxBar::SetScaleMode(AuxScaleMode mode)
{
	scaleMode = mode;
	QSignalBlocker b(scaleCombo);
	int idx = scaleCombo->findData(int(mode));
	if (idx >= 0)
		scaleCombo->setCurrentIndex(idx);
	if (out)
		out->SetScaleMode(scaleMode);
	if (thumbnail)
		thumbnail->SetScaleMode(scaleMode);
}

void AuxBar::OnScaleChanged(int idx)
{
	if (idx < 0)
		return;
	scaleMode = static_cast<AuxScaleMode>(scaleCombo->itemData(idx).toInt());
	if (out)
		out->SetScaleMode(scaleMode);
	if (thumbnail)
		thumbnail->SetScaleMode(scaleMode);
}

bool AuxBar::IsProgramOrPreview() const
{
	return targetType == AuxTargetType::Program || targetType == AuxTargetType::Preview;
}

void AuxBar::AssignByName(const QString &name)
{
	if (weak) {
		obs_weak_source_release(weak);
		weak = nullptr;
	}
	targetSourceName.clear();

	if (name == QString::fromLatin1(kSpecialProgram)) {
		targetType = AuxTargetType::Program;
	} else if (name == QString::fromLatin1(kSpecialPreview)) {
		targetType = AuxTargetType::Preview;
	} else if (!name.isEmpty()) {
		targetType = AuxTargetType::Source;
		targetSourceName = name;
		obs_source_t *s = obs_get_source_by_name(name.toUtf8().constData());
		if (s) {
			weak = obs_source_get_weak_source(s);
			obs_source_release(s);
		}
	} else {
		targetType = AuxTargetType::None;
	}
	ApplyToOutput();
}

void AuxBar::ApplyToOutput()
{
	obs_source_t *s = nullptr;
	if (targetType == AuxTargetType::Program) {
		s = obs_get_output_source(0);
		if (!s)
			s = obs_frontend_get_current_scene();
	} else if (targetType == AuxTargetType::Preview) {
		s = obs_frontend_get_current_preview_scene();
		if (!s)
			s = obs_frontend_get_current_scene();
	} else if (targetType == AuxTargetType::Source) {
		s = weak ? obs_weak_source_get_source(weak) : nullptr;
	}

	if (out) {
		out->SetScaleMode(scaleMode);
		out->SetSource(s);
	}
	if (thumbnail) {
		thumbnail->SetScaleMode(scaleMode);
		thumbnail->SetSource(s);
	}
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
	// Sorgente assegnata cancellata o scomparsa: torna a nero e rilascia i riferimenti
	// (uscita e thumbnail tengono un riferimento forte alla sorgente).
	if (targetType == AuxTargetType::Source) {
		obs_source_t *s = weak ? obs_weak_source_get_source(weak) : nullptr;
		bool gone = !s || obs_source_removed(s);
		obs_source_release(s);
		if (gone) {
			if (weak) {
				obs_weak_source_release(weak);
				weak = nullptr;
			}
			targetType = AuxTargetType::None;
			targetSourceName.clear();
			ApplyToOutput();
		}
	}

	QString cur = CurrentName();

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
	combo->addItem(QStringLiteral("[OBS] Program"), QString::fromLatin1(kSpecialProgram));
	combo->addItem(QStringLiteral("[OBS] Preview"), QString::fromLatin1(kSpecialPreview));
	for (const auto &e : scenes)
		combo->addItem(QStringLiteral("[Scena] ") + e.first, e.first);
	for (const auto &e : inputs)
		combo->addItem(QStringLiteral("[Fonte] ") + e.first, e.first);

	int idx = combo->findData(cur);
	if (idx >= 0) {
		combo->setCurrentIndex(idx);
	} else if (!cur.isEmpty() && targetType == AuxTargetType::Source) {
		// La sorgente non esiste più: reset a nero
		if (weak) {
			obs_weak_source_release(weak);
			weak = nullptr;
		}
		targetType = AuxTargetType::None;
		combo->setCurrentIndex(0);
		ApplyToOutput();
	} else {
		combo->setCurrentIndex(0);
	}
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
		wantOn = true;
		if (out)
			return;
		out = new AuxOutput();
		out->SetScaleMode(scaleMode);
		connect(out, &AuxOutput::dismissed, this,
			[this]() {
			wantOn = false;
			Shutdown(false);
		});
		ApplyToOutput();
		out->ShowOnScreen(screen);
		toggle->setText(QStringLiteral("ON AIR"));
		if (thumbFrame) {
			thumbFrame->setStyleSheet(QStringLiteral(
				"QFrame#thumbFrame { border: 2px solid #e74c3c; border-radius: 4px; background: #111111; }"));
			thumbFrame->setToolTip(QStringLiteral("Monitor AUX LIVE (ON AIR)"));
		}
	} else {
		wantOn = false;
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
	if (thumbFrame) {
		thumbFrame->setStyleSheet(QStringLiteral(
			"QFrame#thumbFrame { border: 2px solid #444444; border-radius: 4px; background: #111111; }"));
		thumbFrame->setToolTip(QStringLiteral("Monitor AUX live (Standby)"));
	}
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

	autoStartOnLaunch = new QCheckBox(
		QStringLiteral("Attiva le uscite all'avvio di OBS"), this);
	autoStartOnLaunch->setToolTip(
		QStringLiteral("Se attivo, all'avvio di OBS riaccende le uscite che erano ON alla chiusura.\n"
		               "Se disattivo, tutte le uscite partono sempre spente."));
	lay->addWidget(autoStartOnLaunch);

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

void AuxDock::UpdateProgramPreview()
{
	for (AuxBar *b : bars) {
		if (b->IsProgramOrPreview())
			b->ApplyToOutput();
	}
}

void AuxDock::ShutdownAll()
{
	for (AuxBar *b : bars)
		b->Shutdown(true);
}

void AuxDock::SyncFromBars()
{
	for (AuxBar *b : bars) {
		const QString &k = b->Key();
		QString n = b->CurrentName();
		if (n.isEmpty())
			assignments.remove(k);
		else
			assignments[k] = n;
		if (b->WantsOn())
			onKeys.insert(k);
		else
			onKeys.remove(k);
		if (b->CustomName().isEmpty())
			names.remove(k);
		else
			names[k] = b->CustomName();
		scaleModes[k] = int(b->CurrentScaleMode());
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
	SyncFromBars();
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
		bar->SetCustomName(names.value(key));
		bar->AssignByName(assignments.value(key));
		bar->SetScaleMode(static_cast<AuxScaleMode>(scaleModes.value(key, int(AuxScaleMode::Fit))));
		bar->RefreshSources();
		if (onKeys.contains(key))
			bar->SetOn(true); // riaccende dopo riconnessione monitor o cambio collection
	}
	emptyLabel->setVisible(bars.empty());
}

void AuxDock::Save(obs_data_t *data)
{
	SyncFromBars();
	QSet<QString> keys;
	for (auto it = assignments.constBegin(); it != assignments.constEnd(); ++it)
		keys.insert(it.key());
	for (auto it = names.constBegin(); it != names.constEnd(); ++it)
		keys.insert(it.key());
	for (auto it = scaleModes.constBegin(); it != scaleModes.constEnd(); ++it)
		keys.insert(it.key());
	keys.unite(onKeys);

	obs_data_array_t *arr = obs_data_array_create();
	for (const QString &k : keys) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "screen", k.toUtf8().constData());
		obs_data_set_string(item, "source", assignments.value(k).toUtf8().constData());
		obs_data_set_string(item, "name", names.value(k).toUtf8().constData());
		obs_data_set_int(item, "scale_mode", scaleModes.value(k, int(AuxScaleMode::Fit)));
		obs_data_set_bool(item, "on", onKeys.contains(k));
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "aux_outputs", arr);
	obs_data_array_release(arr);
	obs_data_set_bool(data, "aux_include_main", includeMain->isChecked());
	obs_data_set_bool(data, "aux_auto_start", autoStartOnLaunch->isChecked());
}

void AuxDock::Load(obs_data_t *data)
{
	ClearBars(); // niente sync: i dati vecchi appartengono alla collezione precedente
	assignments.clear();
	names.clear();
	scaleModes.clear();
	onKeys.clear();

	bool autoStart = obs_data_get_bool(data, "aux_auto_start");
	{
		QSignalBlocker b(autoStartOnLaunch);
		autoStartOnLaunch->setChecked(autoStart);
	}

	obs_data_array_t *arr = obs_data_get_array(data, "aux_outputs");
	if (arr) {
		size_t cnt = obs_data_array_count(arr);
		for (size_t i = 0; i < cnt; i++) {
			obs_data_t *item = obs_data_array_item(arr, i);
			QString k = QString::fromUtf8(obs_data_get_string(item, "screen"));
			QString s = QString::fromUtf8(obs_data_get_string(item, "source"));
			QString n = QString::fromUtf8(obs_data_get_string(item, "name"));
			int sm = (int)obs_data_get_int(item, "scale_mode");
			bool wasOn = obs_data_get_bool(item, "on");

			if (!k.isEmpty()) {
				if (!s.isEmpty())
					assignments[k] = s;
				if (!n.isEmpty())
					names[k] = n;
				scaleModes[k] = sm;
				// Se autoStart è abilitato, o se non è il primo caricamento (cambio collection),
				// ripristiniamo lo stato ON salvato.
				if ((!firstLoad || autoStart) && wasOn)
					onKeys.insert(k);
			}
			obs_data_release(item);
		}
		obs_data_array_release(arr);
	}
	{
		QSignalBlocker b(includeMain);
		includeMain->setChecked(obs_data_get_bool(data, "aux_include_main"));
	}
	firstLoad = false;
	RebuildBars();
}
