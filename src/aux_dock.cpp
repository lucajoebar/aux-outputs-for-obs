#include "aux_dock.hpp"
#include "plugin-support.h"
#include "aux_common.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/base.h>

#include <QCheckBox>
#include <QCoreApplication>
#include <QFile>
#include <QDockWidget>
#include <QDir>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------- AuxDock

static void OnSourceSignal(void *p, calldata_t *)
{
	QMetaObject::invokeMethod(static_cast<AuxDock *>(p), "ScheduleRefresh", Qt::QueuedConnection);
}

static const char *kSignals[] = {"source_create", "source_destroy", "source_remove", "source_rename"};

AuxDock::AuxDock(QWidget *parent) : QWidget(parent)
{
	auto *lay = new QVBoxLayout(this);
	// Impostazioni che si toccano di rado: stanno nel menu ⚙. Questi controlli (nascosti) ne
	// tengono lo stato, così salvataggio e segnali restano quelli di sempre.
	includeMain = new QCheckBox(Tr("AuxOutputs.Dock.IncludeMain"), this);
	includeMain->setVisible(false);
	autoStartOnLaunch = new QCheckBox(Tr("AuxOutputs.Dock.AutoStart"), this);
	autoStartOnLaunch->setVisible(false);
	thumbRefreshCombo = new QComboBox(this);
	thumbRefreshCombo->setVisible(false);
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Static"), int(AuxThumbRefresh::Static));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Hz1"), int(AuxThumbRefresh::Hz1));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Hz5"), int(AuxThumbRefresh::Hz5));
	thumbRefreshCombo->addItem(Tr("AuxOutputs.Thumbs.Realtime"), int(AuxThumbRefresh::Realtime));
	thumbRefreshCombo->setCurrentIndex(thumbRefreshCombo->findData(int(thumbRefresh)));

	// ⚙ chiude la riga degli snapshot: tutta la parte alta del pannello sta su una riga
	settingsButton = new QToolButton(this);
	settingsButton->setText(QString::fromUtf8("\xE2\x9A\x99")); // ⚙
	settingsButton->setToolTip(Tr("AuxOutputs.Dock.Settings"));
	settingsButton->setPopupMode(QToolButton::InstantPopup);
	settingsButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
	settingsButton->setMinimumWidth(30);
	auto *settingsMenu = new QMenu(settingsButton);
	settingsButton->setMenu(settingsMenu);
	connect(settingsMenu, &QMenu::aboutToShow, this, [this, settingsMenu]() { FillSettingsMenu(settingsMenu); });

	auto *snapRow = new QHBoxLayout;
	snapRow->addWidget(new QLabel(Tr("AuxOutputs.Dock.Snapshots"), this));
	snapshotCombo = new QComboBox(this);
	snapshotCombo->setToolTip(Tr("AuxOutputs.Dock.Snapshots.Tooltip"));
	snapshotCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	// Non si allarga quanto il testo più lungo: non deve essere lui a decidere la larghezza del pannello
	snapshotCombo->setMinimumContentsLength(6);
	snapshotCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	snapshotRecallButton = new QPushButton(Tr("AuxOutputs.Dock.Snapshot.Recall"), this);
	// QPushButton con menu: disegna la freccia accanto al testo (QToolButton la sovrappone)
	snapshotMenuButton = new QPushButton(Tr("AuxOutputs.Dock.Snapshot.Manage"), this);
	snapshotMenuButton->setToolTip(Tr("AuxOutputs.Dock.Snapshot.ManageTooltip"));
	auto *snapMenu = new QMenu(snapshotMenuButton);
	QAction *saveNew = snapMenu->addAction(Tr("AuxOutputs.Dock.Snapshot.SaveNew"));
	snapshotUpdateAction = snapMenu->addAction(QString());
	snapMenu->addSeparator();
	snapshotRenameAction = snapMenu->addAction(QString());
	snapshotDeleteAction = snapMenu->addAction(QString());
	snapshotMenuButton->setMenu(snapMenu);
	connect(snapMenu, &QMenu::aboutToShow, this, &AuxDock::UpdateSnapshotMenu);
	connect(saveNew, &QAction::triggered, this, &AuxDock::OnSnapshotSaveClicked);
	connect(snapshotUpdateAction, &QAction::triggered, this, &AuxDock::OnSnapshotUpdateClicked);
	connect(snapshotRenameAction, &QAction::triggered, this, &AuxDock::OnSnapshotRenameClicked);
	connect(snapshotDeleteAction, &QAction::triggered, this, &AuxDock::OnSnapshotDeleteClicked);
	snapRow->addWidget(snapshotCombo, 1);
	snapRow->addWidget(snapshotRecallButton);
	snapRow->addWidget(snapshotMenuButton);
	snapRow->addSpacing(6);
	snapRow->addWidget(settingsButton);
	lay->addLayout(snapRow);
	connect(snapshotRecallButton, &QPushButton::clicked, this, &AuxDock::OnSnapshotRecallClicked);
	UpdateSnapshotControls();
	connect(thumbRefreshCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
		&AuxDock::OnThumbRefreshChanged);

	barsLayout = new QVBoxLayout;
	lay->addLayout(barsLayout);

	emptyLabel = new QLabel(Tr("AuxOutputs.Dock.NoMonitors"), this);
	lay->addWidget(emptyLabel);

	addNetButton = new QPushButton(Tr("AuxOutputs.Dock.AddNet"), this);
	addNetButton->setToolTip(Tr("AuxOutputs.Dock.AddNet.Tooltip"));
	lay->addWidget(addNetButton);
	connect(addNetButton, &QPushButton::clicked, this, &AuxDock::AddNetworkAux);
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
	connect(&refreshTimer, &QTimer::timeout, this, &AuxDock::RefreshSources);

	connect(includeMain, &QCheckBox::toggled, this, &AuxDock::RebuildBars);
	connect(qGuiApp, &QGuiApplication::screenAdded, this, &AuxDock::OnScreenAdded);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, &AuxDock::OnScreenRemoved);
	for (QScreen *s : QGuiApplication::screens())
		connect(s, &QScreen::geometryChanged, this, &AuxDock::ScheduleRebuild);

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
		if (b->NetResolutionSetting().isNull())
			netResolutions.remove(k);
		else
			netResolutions[k] = b->NetResolutionSetting();
		if (b->IsLocked())
			lockedKeys.insert(k);
		else
			lockedKeys.remove(k);
		if (b->NetWanted(AuxNet::Protocol::Ndi))
			ndiKeys.insert(k);
		else
			ndiKeys.remove(k);
		if (b->NetWanted(AuxNet::Protocol::Omt))
			omtKeys.insert(k);
		else
			omtKeys.remove(k);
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
		if (b->IsVirtual()) {
			barsLayout->removeWidget(b);
			if (netAuxes.contains(b->Number())) {
				keep.insert(b->Key(), b);
			} else {
				b->Shutdown(true);
				delete b;
			}
			continue;
		}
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
			SetupBar(bar);
			if (onKeys.contains(w.key))
				bar->SetOn(true); // riaccende dopo riconnessione monitor o cambio collection
		}
		barsLayout->addWidget(bar);
		bars.push_back(bar);
	}

	// 3) Aux solo di rete, dopo quelle con monitor
	for (int n : netAuxes) {
		const QString k = NetKey(n);
		AuxBar *bar = keep.value(k, nullptr);
		if (!bar) {
			bar = new AuxBar(nullptr, k, n, this, true);
			SetupBar(bar);
			connect(bar, &AuxBar::removeRequested, this, &AuxDock::RemoveNetworkAux, Qt::QueuedConnection);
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
	for (auto it = netResolutions.constBegin(); it != netResolutions.constEnd(); ++it)
		keys.insert(it.key());
	keys.unite(onKeys);
	keys.unite(lockedKeys);
	keys.unite(ndiKeys);
	keys.unite(omtKeys);

	obs_data_array_t *arr = obs_data_array_create();
	for (const QString &k : keys) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "screen", k.toUtf8().constData());
		obs_data_set_string(item, "source", assignments.value(k).toUtf8().constData());
		obs_data_set_string(item, "name", names.value(k).toUtf8().constData());
		obs_data_set_int(item, "scale_mode", scaleModes.value(k, int(AuxScaleMode::Fit)));
		obs_data_set_bool(item, "on", onKeys.contains(k));
		obs_data_set_bool(item, "locked", lockedKeys.contains(k));
		obs_data_set_bool(item, "ndi", ndiKeys.contains(k));
		obs_data_set_bool(item, "omt", omtKeys.contains(k));
		const QSize nr = netResolutions.value(k);
		obs_data_set_int(item, "net_width", nr.width());
		obs_data_set_int(item, "net_height", nr.height());
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "aux_outputs", arr);
	obs_data_array_release(arr);
	{
		obs_data_array_t *na = obs_data_array_create();
		for (int n : netAuxes) {
			obs_data_t *item = obs_data_create();
			obs_data_set_int(item, "number", n);
			obs_data_array_push_back(na, item);
			obs_data_release(item);
		}
		obs_data_set_array(data, "aux_network_outputs", na);
		obs_data_array_release(na);
	}
	obs_data_set_bool(data, "aux_include_main", includeMain->isChecked());
	obs_data_set_bool(data, "aux_auto_start", autoStartOnLaunch->isChecked());
	obs_data_set_int(data, "aux_thumb_refresh", int(thumbRefresh));

	obs_data_array_t *snaps = obs_data_array_create();
	for (const Snapshot &s : snapshots) {
		obs_data_t *sd = obs_data_create();
		obs_data_set_string(sd, "name", s.name.toUtf8().constData());
		obs_data_array_t *entries = obs_data_array_create();
		for (auto it = s.entries.constBegin(); it != s.entries.constEnd(); ++it) {
			obs_data_t *e = obs_data_create();
			obs_data_set_string(e, "screen", it.key().toUtf8().constData());
			obs_data_set_string(e, "source", it.value().source.toUtf8().constData());
			obs_data_set_int(e, "scale_mode", it.value().scale);
			obs_data_set_bool(e, "on", it.value().on);
			obs_data_array_push_back(entries, e);
			obs_data_release(e);
		}
		obs_data_set_array(sd, "entries", entries);
		obs_data_array_release(entries);
		obs_data_array_push_back(snaps, sd);
		obs_data_release(sd);
	}
	obs_data_set_array(data, "aux_snapshots", snaps);
	obs_data_array_release(snaps);
	obs_data_set_string(data, "aux_last_snapshot", lastSnapshot.toUtf8().constData());
}

void AuxDock::Load(obs_data_t *data)
{
	ClearBars(); // niente sync: i dati vecchi appartengono alla collezione precedente
	assignments.clear();
	names.clear();
	scaleModes.clear();
	netResolutions.clear();
	onKeys.clear();
	lockedKeys.clear();
	ndiKeys.clear();
	omtKeys.clear();
	netAuxes.clear();
	if (obs_data_array_t *na = obs_data_get_array(data, "aux_network_outputs")) {
		for (size_t i = 0; i < obs_data_array_count(na); i++) {
			obs_data_t *item = obs_data_array_item(na, i);
			int n = (int)obs_data_get_int(item, "number");
			if (n > 0 && !netAuxes.contains(n))
				netAuxes.append(n);
			obs_data_release(item);
		}
		obs_data_array_release(na);
	}
	snapshots.clear();
	lastSnapshot = QString::fromUtf8(obs_data_get_string(data, "aux_last_snapshot"));

	obs_data_array_t *snaps = obs_data_get_array(data, "aux_snapshots");
	if (snaps) {
		size_t n = obs_data_array_count(snaps);
		for (size_t i = 0; i < n; i++) {
			obs_data_t *sd = obs_data_array_item(snaps, i);
			Snapshot s;
			s.name = QString::fromUtf8(obs_data_get_string(sd, "name")).trimmed();
			obs_data_array_t *entries = obs_data_get_array(sd, "entries");
			size_t m = entries ? obs_data_array_count(entries) : 0;
			for (size_t j = 0; j < m; j++) {
				obs_data_t *e = obs_data_array_item(entries, j);
				QString k = QString::fromUtf8(obs_data_get_string(e, "screen"));
				if (!k.isEmpty()) {
					SnapshotEntry se;
					se.source = QString::fromUtf8(obs_data_get_string(e, "source"));
					se.scale = (int)obs_data_get_int(e, "scale_mode");
					se.on = obs_data_get_bool(e, "on");
					s.entries.insert(k, se);
				}
				obs_data_release(e);
			}
			obs_data_array_release(entries);
			if (!s.name.isEmpty() && FindSnapshot(s.name) < 0)
				snapshots.append(s);
			obs_data_release(sd);
		}
		obs_data_array_release(snaps);
	}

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
				const QSize nr((int)obs_data_get_int(item, "net_width"),
					       (int)obs_data_get_int(item, "net_height"));
				if (!nr.isNull())
					netResolutions[k] = nr;
				if (obs_data_get_bool(item, "locked"))
					lockedKeys.insert(k);
				if (obs_data_get_bool(item, "ndi"))
					ndiKeys.insert(k);
				if (obs_data_get_bool(item, "omt"))
					omtKeys.insert(k);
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
	// "aux" è la posizione nel pannello (prima le uscite con monitor, poi quelle solo di rete)
	for (size_t i = 0; i < bars.size(); i++) {
		AuxBar *b = bars[i];
		if (!screenKey.isEmpty()) {
			if (b->Key() == screenKey)
				return b;
		} else if (aux > 0 && (int)i + 1 == aux) {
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
	for (size_t i = 0; i < bars.size(); i++) {
		AuxBar *b = bars[i];
		obs_data_t *it = obs_data_create();
		obs_data_set_int(it, "aux", (long long)i + 1);
		obs_data_set_bool(it, "virtual", b->IsVirtual());
		obs_data_set_string(it, "label", b->DefaultName().toUtf8().constData());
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
			kind = (s && obs_scene_from_source(s)) ? QStringLiteral("scene") : QStringLiteral("source");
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
		obs_data_set_bool(it, "ndi", b->NetActive(AuxNet::Protocol::Ndi));
		obs_data_set_bool(it, "omt", b->NetActive(AuxNet::Protocol::Omt));
		obs_data_set_string(it, "streamName", b->StreamName().toUtf8().constData());
		const QSize nr = b->NetResolutionSetting(), ns = b->NetSize();
		const QString nrText = nr.isNull()      ? QStringLiteral("canvas")
				       : nr.width() < 0 ? QStringLiteral("monitor")
							: QStringLiteral("%1x%2").arg(nr.width()).arg(nr.height());
		obs_data_set_string(it, "netResolution", nrText.toUtf8().constData());
		obs_data_set_int(it, "netWidth", ns.width());
		obs_data_set_int(it, "netHeight", ns.height());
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

	obs_data_array_t *snaps = obs_data_array_create();
	int index = 0;
	for (const Snapshot &s : snapshots) {
		obs_data_t *o = obs_data_create();
		obs_data_set_string(o, "name", s.name.toUtf8().constData());
		obs_data_set_int(o, "index", ++index);
		obs_data_set_bool(o, "active", IsSnapshotActive(s));
		obs_data_array_push_back(snaps, o);
		obs_data_release(o);
	}
	obs_data_set_array(out, "snapshots", snaps);
	obs_data_array_release(snaps);
	obs_data_set_string(out, "lastSnapshot", lastSnapshot.toUtf8().constData());
	// Librerie di rete disponibili su questo computer (NDI: runtime installato dall'utente)
	obs_data_set_bool(out, "ndiAvailable", AuxNet::NdiAvailable());
	obs_data_set_bool(out, "omtAvailable", AuxNet::OmtAvailable());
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
	if (want && b->IsVirtual()) {
		r.ok = false;
		r.error = QStringLiteral("Network-only output: use SetNetwork");
		return r;
	}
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
	if (want && !b->MonitorPresent() && !b->IsVirtual()) {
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

AuxDock::ApiResult AuxDock::ApiSetNetwork(int aux, const QString &screenKey, const QString &protocol, int mode)
{
	ApiResult r;
	AuxBar *b = FindBar(aux, screenKey);
	if (!b) {
		r.ok = false;
		r.error = QStringLiteral("Aux not found");
		return r;
	}
	AuxNet::Protocol p;
	if (protocol.compare(QStringLiteral("ndi"), Qt::CaseInsensitive) == 0) {
		p = AuxNet::Protocol::Ndi;
	} else if (protocol.compare(QStringLiteral("omt"), Qt::CaseInsensitive) == 0) {
		p = AuxNet::Protocol::Omt;
	} else {
		r.ok = false;
		r.error = QStringLiteral("Unknown protocol: ") + protocol;
		return r;
	}
	bool want = (mode == 2) ? !b->NetActive(p) : (mode == 1);
	QString err = b->SetNetwork(p, want, false);
	if (!err.isEmpty()) {
		r.ok = false;
		r.error = err;
	}
	return r;
}

void AuxDock::IdentifyAll(bool on)
{
	for (AuxBar *b : bars)
		if (!b->IsLocked() && (b->MonitorPresent() || b->IsVirtual() || !on))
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
	// Con le schermate ID accese l'ingranaggio diventa giallo: si spengono dal suo menu
	const bool ident = AnyIdentifying();
	settingsButton->setStyleSheet(
		ident ? QStringLiteral("QToolButton { background:#f1c40f; color:black; border-radius:3px; }"
				       "QToolButton::menu-indicator { image: none; width: 0; }")
		      : QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
	settingsButton->setToolTip(Tr(ident ? "AuxOutputs.Dock.Settings.Identifying" : "AuxOutputs.Dock.Settings"));
	UpdateSnapshotControls();
}

// ---------------------------------------------------------------- Snapshot

AuxBar *AuxDock::BarByKey(const QString &key) const
{
	for (AuxBar *b : bars)
		if (b->Key() == key)
			return b;
	return nullptr;
}

int AuxDock::FindSnapshot(const QString &name) const
{
	for (int i = 0; i < snapshots.size(); i++)
		if (snapshots[i].name.compare(name.trimmed(), Qt::CaseInsensitive) == 0)
			return i;
	return -1;
}

// Attivo = lo stato attuale di tutte le uscite dello snapshot coincide con quello salvato
bool AuxDock::IsSnapshotActive(const Snapshot &s) const
{
	if (s.entries.isEmpty())
		return false;
	for (auto it = s.entries.constBegin(); it != s.entries.constEnd(); ++it) {
		const QString &k = it.key();
		const SnapshotEntry &e = it.value();
		QString src;
		int scale;
		bool on;
		if (AuxBar *b = BarByKey(k)) {
			src = b->CurrentName();
			scale = int(b->CurrentScaleMode());
			on = b->WantsOn();
		} else {
			src = assignments.value(k);
			scale = scaleModes.value(k, int(AuxScaleMode::Fit));
			on = onKeys.contains(k);
		}
		if (src != e.source || scale != e.scale || on != e.on)
			return false;
	}
	return true;
}

AuxDock::ApiResult AuxDock::SaveSnapshot(const QString &name)
{
	ApiResult r;
	QString n = name.trimmed();
	if (n.isEmpty()) {
		r.ok = false;
		r.error = QStringLiteral("Missing snapshot name");
		return r;
	}
	SyncFromBars();
	QSet<QString> keys;
	for (AuxBar *b : bars)
		keys.insert(b->Key());
	for (auto it = assignments.constBegin(); it != assignments.constEnd(); ++it)
		keys.insert(it.key());
	for (auto it = scaleModes.constBegin(); it != scaleModes.constEnd(); ++it)
		keys.insert(it.key());
	keys.unite(onKeys);

	Snapshot s;
	s.name = n;
	for (const QString &k : keys) {
		SnapshotEntry e;
		e.source = assignments.value(k);
		e.scale = scaleModes.value(k, int(AuxScaleMode::Fit));
		e.on = onKeys.contains(k);
		s.entries.insert(k, e);
	}
	int idx = FindSnapshot(n);
	if (idx >= 0)
		snapshots[idx] = s;
	else
		snapshots.append(s);
	lastSnapshot = n;
	UpdateSnapshotControls();
	stateTimer.start();
	return r;
}

AuxDock::ApiResult AuxDock::RecallSnapshot(const QString &name)
{
	ApiResult r;
	int idx = FindSnapshot(name);
	if (idx < 0) {
		r.ok = false;
		r.error = QStringLiteral("Snapshot not found: ") + name;
		return r;
	}
	const Snapshot s = snapshots[idx];
	SyncFromBars();
	int missing = 0;
	for (auto it = s.entries.constBegin(); it != s.entries.constEnd(); ++it) {
		const QString &k = it.key();
		const SnapshotEntry &e = it.value();
		if (AuxBar *b = BarByKey(k)) {
			if (b->IsLocked())
				continue; // le uscite bloccate non si toccano
			if (!b->SelectSource(e.source)) {
				b->SelectSource(QString()); // sorgente sparita: meglio nero che un'immagine sbagliata
				missing++;
			}
			b->SetScaleMode(static_cast<AuxScaleMode>(e.scale));
			if (b->IsOn() != e.on)
				b->SetOn(e.on);
		} else {
			// Monitor scollegato: lo stato verrà applicato quando torna
			if (lockedKeys.contains(k))
				continue;
			if (e.source.isEmpty())
				assignments.remove(k);
			else
				assignments[k] = e.source;
			scaleModes[k] = e.scale;
			if (e.on)
				onKeys.insert(k);
			else
				onKeys.remove(k);
		}
	}
	if (missing)
		obs_log(LOG_WARNING, "snapshot '%s': %d sorgenti non trovate, uscite a nero",
			s.name.toUtf8().constData(), missing);
	lastSnapshot = s.name;
	UpdateSnapshotControls();
	stateTimer.start();
	return r;
}

AuxDock::ApiResult AuxDock::RecallSnapshotAt(int index)
{
	if (index < 1 || index > snapshots.size()) {
		ApiResult r;
		r.ok = false;
		r.error = QStringLiteral("Snapshot not found: #") + QString::number(index);
		return r;
	}
	return RecallSnapshot(snapshots[index - 1].name);
}

AuxDock::ApiResult AuxDock::DeleteSnapshot(const QString &name)
{
	ApiResult r;
	int idx = FindSnapshot(name);
	if (idx < 0) {
		r.ok = false;
		r.error = QStringLiteral("Snapshot not found: ") + name;
		return r;
	}
	if (lastSnapshot.compare(snapshots[idx].name, Qt::CaseInsensitive) == 0)
		lastSnapshot.clear();
	snapshots.removeAt(idx);
	UpdateSnapshotControls();
	stateTimer.start();
	return r;
}

AuxDock::ApiResult AuxDock::RenameSnapshot(const QString &name, const QString &newName)
{
	ApiResult r;
	int idx = FindSnapshot(name);
	if (idx < 0) {
		r.ok = false;
		r.error = QStringLiteral("Snapshot not found: ") + name;
		return r;
	}
	QString n = newName.trimmed();
	if (n.isEmpty()) {
		r.ok = false;
		r.error = QStringLiteral("Missing new snapshot name");
		return r;
	}
	// Un altro snapshot con lo stesso nome no; cambiare solo maiuscole e minuscole sì
	int other = FindSnapshot(n);
	if (other >= 0 && other != idx) {
		r.ok = false;
		r.error = QStringLiteral("Snapshot name already in use: ") + n;
		return r;
	}
	if (lastSnapshot.compare(snapshots[idx].name, Qt::CaseInsensitive) == 0)
		lastSnapshot = n;
	snapshots[idx].name = n;
	UpdateSnapshotControls();
	stateTimer.start();
	return r;
}

// Elenco nel pannello: il pallino indica lo snapshot che corrisponde allo stato attuale
void AuxDock::UpdateSnapshotControls()
{
	QStringList labels, values;
	for (const Snapshot &s : snapshots) {
		labels << (IsSnapshotActive(s) ? QString::fromUtf8("\u25CF ") + s.name : s.name);
		values << s.name;
	}
	if (snapshots.isEmpty()) {
		labels << Tr("AuxOutputs.Dock.Snapshot.None");
		values << QString();
	}
	// Ricostruisce l'elenco solo se è cambiato: altrimenti un menu aperto si richiuderebbe da solo
	bool same = snapshotCombo->count() == labels.size();
	for (int i = 0; same && i < labels.size(); i++)
		same = snapshotCombo->itemText(i) == labels[i] && snapshotCombo->itemData(i).toString() == values[i];
	if (!same) {
		QString selected = snapshotCombo->currentData().toString();
		if (selected.isEmpty())
			selected = lastSnapshot;
		QSignalBlocker blk(snapshotCombo);
		snapshotCombo->clear();
		for (int i = 0; i < labels.size(); i++)
			snapshotCombo->addItem(labels[i], values[i]);
		int idx = snapshotCombo->findData(selected);
		snapshotCombo->setCurrentIndex(idx >= 0 ? idx : 0);
	}
	snapshotCombo->setEnabled(!snapshots.isEmpty());
	snapshotRecallButton->setEnabled(!snapshots.isEmpty());
	UpdateSnapshotMenu();
}

// Le voci del menu riportano il nome dello snapshot scelto nell'elenco, così è chiaro su quale agiscono
void AuxDock::UpdateSnapshotMenu()
{
	QString name = snapshotCombo->currentData().toString();
	bool has = !name.isEmpty();
	QString shown = has ? name : QStringLiteral("…");
	snapshotUpdateAction->setText(Tr("AuxOutputs.Dock.Snapshot.Update").arg(shown));
	snapshotRenameAction->setText(Tr("AuxOutputs.Dock.Snapshot.RenameItem").arg(shown));
	snapshotDeleteAction->setText(Tr("AuxOutputs.Dock.Snapshot.DeleteItem").arg(shown));
	snapshotUpdateAction->setEnabled(has);
	snapshotRenameAction->setEnabled(has);
	snapshotDeleteAction->setEnabled(has);
}

void AuxDock::OnSnapshotRecallClicked()
{
	QString name = snapshotCombo->currentData().toString();
	if (!name.isEmpty())
		RecallSnapshot(name);
}

void AuxDock::OnSnapshotSaveClicked()
{
	// Nome libero proposto: "Snapshot N" con il primo numero non ancora usato
	int n = snapshots.size() + 1;
	while (FindSnapshot(Tr("AuxOutputs.Dock.Snapshot.DefaultName").arg(n)) >= 0)
		n++;
	QString suggested = Tr("AuxOutputs.Dock.Snapshot.DefaultName").arg(n);
	bool ok = false;
	QString name = QInputDialog::getText(this, Tr("AuxOutputs.Dock.Snapshot.SaveTitle"),
					     Tr("AuxOutputs.Dock.Snapshot.SavePrompt"), QLineEdit::Normal, suggested,
					     &ok)
			       .trimmed();
	if (!ok || name.isEmpty())
		return;
	if (FindSnapshot(name) >= 0 &&
	    QMessageBox::question(this, Tr("AuxOutputs.Dock.Snapshot.SaveTitle"),
				  Tr("AuxOutputs.Dock.Snapshot.Overwrite").arg(name)) != QMessageBox::Yes)
		return;
	SaveSnapshot(name);
	snapshotCombo->setCurrentIndex(snapshotCombo->findData(snapshots[FindSnapshot(name)].name));
}

void AuxDock::OnSnapshotDeleteClicked()
{
	QString name = snapshotCombo->currentData().toString();
	if (name.isEmpty())
		return;
	if (QMessageBox::question(this, Tr("AuxOutputs.Dock.Snapshot.Delete"),
				  Tr("AuxOutputs.Dock.Snapshot.DeleteConfirm").arg(name)) == QMessageBox::Yes)
		DeleteSnapshot(name);
}

void AuxDock::OnSnapshotRenameClicked()
{
	QString name = snapshotCombo->currentData().toString();
	if (name.isEmpty())
		return;
	bool ok = false;
	QString newName = QInputDialog::getText(this, Tr("AuxOutputs.Dock.Snapshot.RenameTitle"),
						Tr("AuxOutputs.Dock.Snapshot.RenamePrompt").arg(name),
						QLineEdit::Normal, name, &ok)
				  .trimmed();
	if (!ok || newName.isEmpty() || newName == name)
		return;
	ApiResult r = RenameSnapshot(name, newName);
	if (!r.ok) {
		QMessageBox::warning(this, Tr("AuxOutputs.Dock.Snapshot.RenameTitle"),
				     Tr("AuxOutputs.Dock.Snapshot.NameInUse").arg(newName));
		return;
	}
	snapshotCombo->setCurrentIndex(snapshotCombo->findData(newName));
}

void AuxDock::OnSnapshotUpdateClicked()
{
	QString name = snapshotCombo->currentData().toString();
	if (name.isEmpty())
		return;
	if (QMessageBox::question(this, Tr("AuxOutputs.Dock.Snapshot.SaveTitle"),
				  Tr("AuxOutputs.Dock.Snapshot.Overwrite").arg(name)) != QMessageBox::Yes)
		return;
	SaveSnapshot(name);
}

// ---- aux solo di rete

// Impostazioni salvate per una barra appena creata (con monitor o solo di rete)
void AuxDock::SetupBar(AuxBar *bar)
{
	const QString &k = bar->Key();
	connect(bar, &AuxBar::changed, this, &AuxDock::ScheduleStateEvent);
	bar->SetThumbRefresh(thumbRefresh);
	bar->SetCustomName(names.value(k));
	bar->AssignByName(assignments.value(k));
	bar->SetScaleMode(static_cast<AuxScaleMode>(scaleModes.value(k, int(AuxScaleMode::Fit))));
	bar->SetNetResolution(netResolutions.value(k));
	bar->SetLocked(lockedKeys.contains(k));
	bar->RefreshSources();
	bar->RestoreNetwork(ndiKeys.contains(k), omtKeys.contains(k));
}

void AuxDock::AddNetworkAux()
{
	int n = 1;
	for (int x : netAuxes)
		n = std::max(n, x + 1);
	netAuxes.append(n);
	RebuildBars();
	ScheduleStateEvent();
}

void AuxDock::RemoveNetworkAux(AuxBar *bar)
{
	if (!bar || !bar->IsVirtual() || std::find(bars.begin(), bars.end(), bar) == bars.end())
		return;
	if (QMessageBox::question(this, Tr("AuxOutputs.Dock.RemoveNet.Title"),
				  Tr("AuxOutputs.Dock.RemoveNet.Text").arg(bar->DisplayName())) != QMessageBox::Yes)
		return;
	const QString k = bar->Key();
	netAuxes.removeAll(bar->Number());
	assignments.remove(k);
	names.remove(k);
	scaleModes.remove(k);
	netResolutions.remove(k);
	lockedKeys.remove(k);
	ndiKeys.remove(k);
	omtKeys.remove(k);
	// Toglie la barra dall'elenco prima di ricostruire, così SyncFromBars non la risalva
	bars.erase(std::remove(bars.begin(), bars.end(), bar), bars.end());
	barsLayout->removeWidget(bar);
	bar->Shutdown(true);
	delete bar;
	RebuildBars();
	ScheduleStateEvent();
}

AuxDock::ApiResult AuxDock::ApiSetNetworkResolution(int aux, const QString &screenKey, const QString &resolution)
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
	const QString v = resolution.trimmed().toLower();
	QSize setting;
	if (v == QStringLiteral("canvas") || v.isEmpty()) {
		setting = QSize(0, 0);
	} else if (v == QStringLiteral("monitor")) {
		if (b->IsVirtual()) {
			r.ok = false;
			r.error = QStringLiteral("Network-only output has no monitor");
			return r;
		}
		setting = QSize(-1, -1);
	} else {
		static const QRegularExpression re(QStringLiteral("^(\\d{2,5})\\s*[x*]\\s*(\\d{2,5})$"));
		QRegularExpressionMatch m = re.match(v);
		const int w = m.hasMatch() ? m.captured(1).toInt() : 0;
		const int h = m.hasMatch() ? m.captured(2).toInt() : 0;
		if (w < 16 || h < 16 || w > 8192 || h > 8192) {
			r.ok = false;
			r.error = QStringLiteral("Invalid resolution: ") + resolution;
			return r;
		}
		setting = QSize(w & ~1, h & ~1);
	}
	b->SetNetResolution(setting);
	return r;
}

// ⚙: le impostazioni del pannello, che si toccano di rado
void AuxDock::FillSettingsMenu(QMenu *menu)
{
	menu->clear();
	menu->setToolTipsVisible(true);
	QAction *ident = menu->addAction(Tr("AuxOutputs.Dock.IdentifyAll"));
	ident->setCheckable(true);
	ident->setChecked(AnyIdentifying());
	ident->setToolTip(Tr("AuxOutputs.Dock.IdentifyAll.Tooltip"));
	connect(ident, &QAction::triggered, this, [this]() { IdentifyAll(!AnyIdentifying()); });
	menu->addSeparator();

	QAction *inc = menu->addAction(Tr("AuxOutputs.Dock.IncludeMain"));
	inc->setCheckable(true);
	inc->setChecked(includeMain->isChecked());
	connect(inc, &QAction::toggled, includeMain, &QCheckBox::setChecked);

	QAction *autoStart = menu->addAction(Tr("AuxOutputs.Dock.AutoStart"));
	autoStart->setCheckable(true);
	autoStart->setChecked(autoStartOnLaunch->isChecked());
	autoStart->setToolTip(Tr("AuxOutputs.Dock.AutoStart.Tooltip"));
	connect(autoStart, &QAction::toggled, autoStartOnLaunch, &QCheckBox::setChecked);

	QMenu *thumbs = menu->addMenu(Tr("AuxOutputs.Dock.Thumbs"));
	thumbs->setToolTipsVisible(true);
	for (int i = 0; i < thumbRefreshCombo->count(); i++) {
		QAction *a = thumbs->addAction(thumbRefreshCombo->itemText(i));
		a->setCheckable(true);
		a->setChecked(i == thumbRefreshCombo->currentIndex());
		a->setToolTip(Tr("AuxOutputs.Thumbs.Tooltip"));
		connect(a, &QAction::triggered, this, [this, i]() { thumbRefreshCombo->setCurrentIndex(i); });
	}
}

// ---- prove dell'interfaccia (solo con AUX_UI_SNAPSHOT_DIR)

void AuxDock::DebugSnapshots(const QString &dir)
{
	QDir().mkpath(dir);
	includeMain->setChecked(true);
	if (netAuxes.isEmpty()) {
		AddNetworkAux();
		AddNetworkAux();
	}
	RebuildBars();
	int i = 0;
	for (AuxBar *b : bars) {
		if (i == 0)
			b->SetCustomName(QStringLiteral("Palco centrale"));
		else if (i == 1)
			b->SetCustomName(QStringLiteral("Regia"));
		b->SetNetwork(AuxNet::Protocol::Omt, i == 1, false);
		i++;
	}
	if (!bars.empty())
		bars.front()->SetLocked(true);

	QWidget *host = parentWidget();
	auto *dw = qobject_cast<QDockWidget *>(host);
	if (dw) {
		dw->setFloating(true);
		dw->show();
	}
	QStringList widths = qEnvironmentVariable("AUX_UI_SNAPSHOT_WIDTHS", QStringLiteral("360,420,480,560,700"))
				     .split(QLatin1Char(','), Qt::SkipEmptyParts);
	QWidget *target = dw ? static_cast<QWidget *>(dw) : static_cast<QWidget *>(this);
	for (const QString &w : widths) {
		int width = w.trimmed().toInt();
		if (width <= 0)
			continue;
		target->resize(width, std::max(sizeHint().height() + 40, 300));
		for (int k = 0; k < 10; k++)
			QCoreApplication::processEvents();
		grab().save(QStringLiteral("%1/dock-%2.png").arg(dir).arg(width));
	}
	QFile f(QStringLiteral("%1/info.txt").arg(dir));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QStringLiteral("minimumSizeHint %1x%2\nsizeHint %3x%4\n")
				.arg(minimumSizeHint().width())
				.arg(minimumSizeHint().height())
				.arg(sizeHint().width())
				.arg(sizeHint().height())
				.toUtf8());
		for (AuxBar *b : bars)
			f.write(QStringLiteral("bar %1 min %2\n").arg(b->DisplayName()).arg(b->minimumSizeHint().width()).toUtf8());
	}
	obs_log(LOG_INFO, "immagini del pannello salvate in %s", dir.toUtf8().constData());
}
