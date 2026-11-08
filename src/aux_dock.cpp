#include "aux_dock.hpp"
#include "aux_common.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/base.h>

#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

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
		Tr("AuxOutputs.Dock.IncludeMain"), this);
	lay->addWidget(includeMain);

	autoStartOnLaunch = new QCheckBox(
		Tr("AuxOutputs.Dock.AutoStart"), this);
	autoStartOnLaunch->setToolTip(Tr("AuxOutputs.Dock.AutoStart.Tooltip"));
	lay->addWidget(autoStartOnLaunch);

	auto *thumbRow = new QHBoxLayout;
	thumbRow->addWidget(new QLabel(Tr("AuxOutputs.Dock.Thumbs"), this));
	thumbRefreshCombo = new QComboBox(this);
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Static"), int(AuxThumbRefresh::Static));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Hz1"), int(AuxThumbRefresh::Hz1));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Hz5"), int(AuxThumbRefresh::Hz5));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Realtime"), int(AuxThumbRefresh::Realtime));
	thumbRefreshCombo->setCurrentIndex(thumbRefreshCombo->findData(int(thumbRefresh)));
	thumbRefreshCombo->setToolTip(Tr("AuxOutputs.Thumbs.Tooltip"));
	thumbRow->addWidget(thumbRefreshCombo, 1);
	lay->addLayout(thumbRow);

	identifyAllButton = new QPushButton(Tr("AuxOutputs.Dock.IdentifyAll"), this);
	identifyAllButton->setCheckable(true);
	identifyAllButton->setToolTip(Tr("AuxOutputs.Dock.IdentifyAll.Tooltip"));
	identifyAllButton->setStyleSheet(QStringLiteral(
		"QPushButton:checked { background:#f1c40f; color:black; font-weight:bold; }"));
	lay->addWidget(identifyAllButton);
	connect(identifyAllButton, &QPushButton::clicked, this, [this]() { IdentifyAll(!AnyIdentifying()); });
	connect(thumbRefreshCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
		&AuxDock::OnThumbRefreshChanged);

	barsLayout = new QVBoxLayout;
	lay->addLayout(barsLayout);

	emptyLabel = new QLabel(
		Tr("AuxOutputs.Dock.NoMonitors"),
		this);
	lay->addWidget(emptyLabel);
	lay->addStretch(1);

	rebuildTimer.setSingleShot(true);
	rebuildTimer.setInterval(500); // aspetta che la configurazione monitor si assesti
	connect(&rebuildTimer, &QTimer::timeout, this, &AuxDock::RebuildBars);
	refreshTimer.setSingleShot(true);
	refreshTimer.setInterval(150);
	stateTimer.setSingleShot(true);
	stateTimer.setInterval(80); // antirimbalzo degli eventi verso il controllo remoto
	connect(&stateTimer, &QTimer::timeout, this, &AuxDock::StateChanged);
	connect(&stateTimer, &QTimer::timeout, this, &AuxDock::UpdateDockControls);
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

void AuxDock::OnThumbRefreshChanged(int idx)
{
	if (idx < 0)
		return;
	thumbRefresh = AuxThumbRefresh(thumbRefreshCombo->itemData(idx).toInt());
	for (AuxBar *b : bars)
		b->SetThumbRefresh(thumbRefresh);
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
	stateTimer.start(); // l'elenco di scene e fonti può essere cambiato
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
		if (b->IsLocked())
			lockedKeys.insert(k);
		else
			lockedKeys.remove(k);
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

// Allinea le barre ai monitor attuali SENZA toccare quelle che restano valide: un'uscita in onda
// non si riavvia quando un altro monitor viene collegato, scollegato o cambia risoluzione.
void AuxDock::RebuildBars()
{
	SyncFromBars(); // salva lo stato delle barre esistenti prima di eventuali eliminazioni

	struct Wanted {
		QScreen *screen;
		QString key;
	};
	std::vector<Wanted> wanted;
	QScreen *mainScreen = MainScreen();
	QList<QScreen *> screens = QGuiApplication::screens();
	std::sort(screens.begin(), screens.end(), [](QScreen *a, QScreen *b) {
		QRect ga = a->geometry(), gb = b->geometry();
		return ga.x() != gb.x() ? ga.x() < gb.x() : ga.y() < gb.y();
	});
	QMap<QString, int> dup;
	for (QScreen *s : screens) {
		QString base = s->name() + QStringLiteral("|") + s->serialNumber();
		int n = dup[base]++;
		QString key = n ? base + QStringLiteral("#") + QString::number(n) : base;
		if (s == mainScreen && !includeMain->isChecked())
			continue;
		wanted.push_back({s, key});
	}

	// 1) Tieni le barre il cui monitor esiste ancora (stesso id e stesso schermo), elimina le altre
	QMap<QString, AuxBar *> keep;
	for (AuxBar *b : bars) {
		bool valid = false;
		for (const Wanted &w : wanted)
			if (w.key == b->Key() && w.screen == b->Screen()) {
				valid = true;
				break;
			}
		barsLayout->removeWidget(b);
		if (valid) {
			keep.insert(b->Key(), b);
		} else {
			b->Shutdown(true);
			delete b;
		}
	}
	bars.clear();

	// 2) Ordine e numerazione; crea le barre mancanti
	int number = 0;
	for (const Wanted &w : wanted) {
		++number;
		AuxBar *bar = keep.value(w.key, nullptr);
		if (bar) {
			bar->SetNumber(number);
			bar->ScreenChanged();
		} else {
			bar = new AuxBar(w.screen, w.key, number, this);
			connect(bar, &AuxBar::changed, this, &AuxDock::ScheduleStateEvent);
			bar->SetThumbRefresh(thumbRefresh);
			bar->SetCustomName(names.value(w.key));
			bar->AssignByName(assignments.value(w.key));
			bar->SetScaleMode(static_cast<AuxScaleMode>(scaleModes.value(w.key, int(AuxScaleMode::Fit))));
			bar->SetLocked(lockedKeys.contains(w.key));
			bar->RefreshSources();
			if (onKeys.contains(w.key))
				bar->SetOn(true); // riaccende dopo riconnessione monitor o cambio collection
		}
		barsLayout->addWidget(bar);
		bars.push_back(bar);
	}
	emptyLabel->setVisible(bars.empty());
	stateTimer.start();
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
	keys.unite(lockedKeys);

	obs_data_array_t *arr = obs_data_array_create();
	for (const QString &k : keys) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "screen", k.toUtf8().constData());
		obs_data_set_string(item, "source", assignments.value(k).toUtf8().constData());
		obs_data_set_string(item, "name", names.value(k).toUtf8().constData());
		obs_data_set_int(item, "scale_mode", scaleModes.value(k, int(AuxScaleMode::Fit)));
		obs_data_set_bool(item, "on", onKeys.contains(k));
		obs_data_set_bool(item, "locked", lockedKeys.contains(k));
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "aux_outputs", arr);
	obs_data_array_release(arr);
	obs_data_set_bool(data, "aux_include_main", includeMain->isChecked());
	obs_data_set_bool(data, "aux_auto_start", autoStartOnLaunch->isChecked());
	obs_data_set_int(data, "aux_thumb_refresh", int(thumbRefresh));
}

void AuxDock::Load(obs_data_t *data)
{
	ClearBars(); // niente sync: i dati vecchi appartengono alla collezione precedente
	assignments.clear();
	names.clear();
	scaleModes.clear();
	onKeys.clear();
	lockedKeys.clear();

	bool autoStart = obs_data_get_bool(data, "aux_auto_start");
	{
		QSignalBlocker b(autoStartOnLaunch);
		autoStartOnLaunch->setChecked(autoStart);
	}

	{
		int v = obs_data_has_user_value(data, "aux_thumb_refresh")
			? (int)obs_data_get_int(data, "aux_thumb_refresh")
			: int(AuxThumbRefresh::Hz1);
		if (v < 0 || v > int(AuxThumbRefresh::Realtime))
			v = int(AuxThumbRefresh::Hz1);
		QSignalBlocker b(thumbRefreshCombo);
		thumbRefresh = AuxThumbRefresh(v);
		thumbRefreshCombo->setCurrentIndex(thumbRefreshCombo->findData(v));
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
				if (obs_data_get_bool(item, "locked"))
					lockedKeys.insert(k);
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

// ---------------------------------------------------------------- API controllo remoto

void AuxDock::ScheduleStateEvent()
{
	stateTimer.start();
}

AuxBar *AuxDock::FindBar(int aux, const QString &screenKey) const
{
	for (AuxBar *b : bars) {
		if (!screenKey.isEmpty()) {
			if (b->Key() == screenKey)
				return b;
		} else if (aux > 0 && b->Number() == aux) {
			return b;
		}
	}
	return nullptr;
}

static const char *ScaleName(AuxScaleMode m)
{
	switch (m) {
	case AuxScaleMode::Fill:
		return "fill";
	case AuxScaleMode::Stretch:
		return "stretch";
	case AuxScaleMode::Center:
		return "center";
	case AuxScaleMode::Fit:
	default:
		return "fit";
	}
}

void AuxDock::FillState(obs_data_t *out) const
{
	obs_data_array_t *arr = obs_data_array_create();
	for (AuxBar *b : bars) {
		obs_data_t *it = obs_data_create();
		obs_data_set_int(it, "aux", b->Number());
		obs_data_set_string(it, "screen", b->Key().toUtf8().constData());
		obs_data_set_string(it, "monitor", b->MonitorName().toUtf8().constData());
		obs_data_set_string(it, "resolution", b->Resolution().toUtf8().constData());
		obs_data_set_string(it, "name", b->DisplayName().toUtf8().constData());

		QString id = b->SourceId();
		QString kind = QStringLiteral("black");
		QString src;
		if (id == QString::fromLatin1(kSpecialProgram)) {
			kind = QStringLiteral("program");
			src = QStringLiteral("@program");
		} else if (id == QString::fromLatin1(kSpecialPreview)) {
			kind = QStringLiteral("preview");
			src = QStringLiteral("@preview");
		} else if (!id.isEmpty()) {
			src = id;
			obs_source_t *s = obs_get_source_by_name(id.toUtf8().constData());
			kind = (s && obs_scene_from_source(s)) ? QStringLiteral("scene")
							     : QStringLiteral("source");
			obs_source_release(s);
		}
		obs_data_set_string(it, "source", src.toUtf8().constData());
		obs_data_set_string(it, "sourceKind", kind.toUtf8().constData());
		obs_data_set_string(it, "scale", ScaleName(b->CurrentScaleMode()));
		obs_data_set_bool(it, "onAir", b->IsOn());
		obs_data_set_bool(it, "wantsOn", b->WantsOn());
		obs_data_set_bool(it, "monitorPresent", b->MonitorPresent());
		obs_data_set_bool(it, "identify", b->IsIdentifying());
		obs_data_set_bool(it, "locked", b->IsLocked());
		obs_data_array_push_back(arr, it);
		obs_data_release(it);
	}
	obs_data_set_array(out, "auxes", arr);
	obs_data_array_release(arr);

	// Elenchi per i menu a tendina del controllo remoto
	SourceList scenes, inputs;
	EnumerateSources(scenes, inputs);
	auto fill = [&](const char *key, const SourceList &list) {
		obs_data_array_t *a = obs_data_array_create();
		for (const auto &e : list) {
			obs_data_t *o = obs_data_create();
			obs_data_set_string(o, "name", e.first.toUtf8().constData());
			obs_data_array_push_back(a, o);
			obs_data_release(o);
		}
		obs_data_set_array(out, key, a);
		obs_data_array_release(a);
	};
	fill("scenes", scenes);
	fill("sources", inputs);
}

AuxDock::ApiResult AuxDock::ApiSetSource(int aux, const QString &screenKey, const QString &spec)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	if (b->IsLocked()) {
		r.ok = false;
		r.error = QStringLiteral("Output locked");
		return r;
	}
	QString data = spec;
	QString s = spec.trimmed();
	if (s.isEmpty() || s.compare(QStringLiteral("@black"), Qt::CaseInsensitive) == 0)
		data.clear();
	else if (s.compare(QStringLiteral("@program"), Qt::CaseInsensitive) == 0)
		data = QString::fromLatin1(kSpecialProgram);
	else if (s.compare(QStringLiteral("@preview"), Qt::CaseInsensitive) == 0)
		data = QString::fromLatin1(kSpecialPreview);
	if (!b->SelectSource(data)) {
		r.ok = false;
		r.error = QStringLiteral("Source not found: ") + spec;
	}
	return r;
}

AuxDock::ApiResult AuxDock::ApiSetOnAir(int aux, const QString &screenKey, int mode)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	if (b->IsLocked()) {
		r.ok = false;
		r.error = QStringLiteral("Output locked");
		return r;
	}
	bool want = (mode == 2) ? !b->IsOn() : (mode == 1);
	if (want && !b->MonitorPresent()) {
		r.ok = false;
		r.error = QStringLiteral("Monitor not available");
		return r;
	}
	b->SetOn(want);
	return r;
}

AuxDock::ApiResult AuxDock::ApiSetScale(int aux, const QString &screenKey, const QString &mode)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	if (b->IsLocked()) {
		r.ok = false;
		r.error = QStringLiteral("Output locked");
		return r;
	}
	QString m = mode.trimmed().toLower();
	if (m == QStringLiteral("fit"))
		b->SetScaleMode(AuxScaleMode::Fit);
	else if (m == QStringLiteral("fill"))
		b->SetScaleMode(AuxScaleMode::Fill);
	else if (m == QStringLiteral("stretch"))
		b->SetScaleMode(AuxScaleMode::Stretch);
	else if (m == QStringLiteral("center") || m == QStringLiteral("1:1"))
		b->SetScaleMode(AuxScaleMode::Center);
	else {
		r.ok = false;
		r.error = QStringLiteral("Unknown scale mode: ") + mode;
	}
	return r;
}

// Spegne tutte le uscite non bloccate e chiude le schermate di test
void AuxDock::ApiAllOff()
{
	for (AuxBar *b : bars) {
		if (b->IsLocked())
			continue;
		b->SetIdentify(false);
		if (b->IsOn())
			b->SetOn(false);
	}
}

AuxDock::ApiResult AuxDock::ApiSetIdentify(int aux, const QString &screenKey, int mode)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	bool want = (mode == 2) ? !b->IsIdentifying() : (mode == 1);
	if (want && b->IsLocked()) {
		r.ok = false;
		r.error = QStringLiteral("Output locked");
		return r;
	}
	if (want && !b->MonitorPresent()) {
		r.ok = false;
		r.error = QStringLiteral("Monitor not available");
		return r;
	}
	b->SetIdentify(want);
	return r;
}

AuxDock::ApiResult AuxDock::ApiSetLock(int aux, const QString &screenKey, int mode)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	b->SetLocked((mode == 2) ? !b->IsLocked() : (mode == 1));
	return r;
}

void AuxDock::IdentifyAll(bool on)
{
	for (AuxBar *b : bars)
		if (!b->IsLocked() && (b->MonitorPresent() || !on))
			b->SetIdentify(on);
	UpdateDockControls();
}

bool AuxDock::AnyIdentifying() const
{
	for (AuxBar *b : bars)
		if (b->IsIdentifying())
			return true;
	return false;
}

void AuxDock::UpdateDockControls()
{
	QSignalBlocker blk(identifyAllButton);
	identifyAllButton->setChecked(AnyIdentifying());
}
