#include "aux_bar.hpp"
#include "aux_common.hpp"
#include "aux_pattern.hpp"
#include "plugin-support.h"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/base.h>

#include <QCheckBox>
#include <QDesktopServices>
#include <QMessageBox>
#include <QUrl>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QMenu>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QToolButton>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

AuxBar::AuxBar(QScreen *s, const QString &k, int number, QWidget *parent, bool virtualOut)
	: QFrame(parent),
	  key(k),
	  isVirtual(virtualOut),
	  screen(s)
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
	thumbFrame->setToolTip(Tr("AuxOutputs.Bar.Thumb.Standby"));

	auto *thumbLayout = new QVBoxLayout(thumbFrame);
	thumbLayout->setContentsMargins(2, 2, 2, 2);
	thumbLayout->setSpacing(0);

	thumbnail = new AuxThumbnail(thumbFrame);

	ApplyThumbSize();
	thumbLayout->addWidget(thumbnail);
	mainRow->addWidget(thumbFrame);

	auto *rightLay = new QVBoxLayout;
	rightLay->setSpacing(6);

	num = number;
	net = std::make_unique<AuxNetOutput>();
	title = new AuxTitle(this);
	UpdateScreenInfo();
	UpdateTitle();

	// Riga 1: titolo, poi le pillole di stato/comando e il menu ⋯
	auto *top = new QHBoxLayout;
	top->setSpacing(4);
	top->addWidget(title, 1);

	auto makeChip = [this](const QString &label, const char *tip, const char *bg, const char *fg) {
		auto *b = new QPushButton(label, this);
		b->setCheckable(true);
		b->setFixedHeight(22);
		b->setToolTip(Tr(tip));
		b->setStyleSheet(
			QStringLiteral("QPushButton { padding: 0 8px; border-radius: 11px; border: 1px solid #555;"
				       " font-size: 11px; }"
				       "QPushButton:checked { background: %1; border-color: %1; color: %2;"
				       " font-weight: bold; }")
				.arg(QString::fromLatin1(bg), QString::fromLatin1(fg)));
		return b;
	};
	ndiButton = makeChip(QStringLiteral("NDI"), "AuxOutputs.Bar.Ndi.Tooltip", "#27ae60", "white");
	omtButton = makeChip(QStringLiteral("OMT"), "AuxOutputs.Bar.Omt.Tooltip", "#27ae60", "white");
	idButton = makeChip(Tr("AuxOutputs.Bar.Identify"), "AuxOutputs.Bar.Identify.Tooltip", "#f1c40f", "black");
	lockButton = makeChip(QString::fromUtf8("\xF0\x9F\x94\x92"), "AuxOutputs.Bar.Lock.Tooltip", "#2c3e50", "white");

	menuButton = new QToolButton(this);
	menuButton->setText(QString::fromUtf8("\xE2\x8B\xAF")); // ⋯
	menuButton->setFixedSize(26, 22);
	menuButton->setToolTip(Tr("AuxOutputs.Bar.Menu.Tooltip"));
	menuButton->setPopupMode(QToolButton::InstantPopup);
	menuButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
	auto *menu = new QMenu(menuButton);
	menuButton->setMenu(menu);
	connect(menu, &QMenu::aboutToShow, this, [this, menu]() { FillMenu(menu); });

	top->addWidget(ndiButton);
	top->addWidget(omtButton);
	top->addWidget(idButton);
	top->addWidget(lockButton);
	top->addWidget(menuButton);
	rightLay->addLayout(top);

	// Riga 2: i comandi della diretta, sorgente e ON AIR
	auto *row = new QHBoxLayout;
	combo = new QComboBox(this);
	combo->setMinimumHeight(34);
	combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	combo->setMinimumContentsLength(8);
	combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);

	toggle = new QPushButton(Tr("AuxOutputs.Bar.Off"), this);
	toggle->setCheckable(true);
	toggle->setMinimumSize(85, 34);
	toggle->setStyleSheet(
		QStringLiteral("QPushButton:checked { background:#c0392b; color:white; font-weight:bold; }"));

	row->addWidget(combo, 1);
	row->addWidget(toggle);
	rightLay->addLayout(row);

	mainRow->addLayout(rightLay, 1);

	connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AuxBar::OnComboChanged);
	connect(toggle, &QPushButton::toggled, this, &AuxBar::OnToggled);
	connect(idButton, &QPushButton::toggled, this, &AuxBar::OnIdToggled);
	connect(lockButton, &QPushButton::toggled, this, &AuxBar::OnLockToggled);
	connect(ndiButton, &QPushButton::toggled, this, [this](bool on) { OnNetToggled(AuxNet::Protocol::Ndi, on); });
	connect(omtButton, &QPushButton::toggled, this, [this](bool on) { OnNetToggled(AuxNet::Protocol::Omt, on); });
	if (isVirtual)
		toggle->setVisible(false); // niente monitor: si accendono solo NDI e OMT
	UpdateLook();
}

void AuxBar::UpdateTitle()
{
	QString name = customName.isEmpty() ? DefaultName() : customName;
	title->SetText(name, screenInfo);
	title->setToolTip(Tr("AuxOutputs.Bar.RenameTooltip"));
	if (net)
		net->SetName(StreamName());
}

QString AuxBar::StreamName() const
{
	// Il nome personalizzato da solo: non cambia se si collegano o scollegano monitor
	return customName.isEmpty() ? DefaultName() : customName;
}

QString AuxBar::DefaultName() const
{
	return Tr(isVirtual ? "AuxOutputs.Bar.NetName" : "AuxOutputs.Bar.DefaultName").arg(num);
}

// Dimensioni del canvas di OBS: sono quelle degli stream di rete
static QSize CanvasSize()
{
	obs_video_info ovi = {};
	if (obs_get_video_info(&ovi) && ovi.base_width && ovi.base_height)
		return QSize((int)ovi.base_width, (int)ovi.base_height);
	return QSize(1920, 1080);
}

void AuxBar::UpdateScreenInfo()
{
	if (isVirtual) {
		QSize c = NetSize();
		screenInfo = Tr("AuxOutputs.Bar.NetInfo").arg(c.width()).arg(c.height());
		return;
	}
	if (!screen)
		return; // monitor scomparso: resta l'ultima descrizione
	qreal dpr = screen->devicePixelRatio();
	screenInfo = QStringLiteral("%1 %2×%3")
			     .arg(screen->name())
			     .arg(int(screen->size().width() * dpr))
			     .arg(int(screen->size().height() * dpr));
}

// Thumbnail con le proporzioni reali del monitor
void AuxBar::ApplyThumbSize()
{
	const int maxW = 112;
	const int maxH = 63;
	int tw = maxW;
	int th = maxH;
	if (screen || isVirtual) {
		QSize c = NetSize();
		qreal mw = screen ? screen->size().width() : c.width();
		qreal mh = screen ? screen->size().height() : c.height();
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
}

void AuxBar::SetNumber(int n)
{
	if (n == num)
		return;
	num = n;
	UpdateTitle();
	RebuildPattern();
	emit changed();
}

void AuxBar::ScreenChanged()
{
	if (!screen)
		return;
	QString before = screenInfo;
	UpdateScreenInfo();
	if (screenInfo != before) {
		ApplyThumbSize();
		UpdateTitle();
		RebuildPattern();
		emit changed();
	}
	// Se l'uscita è in onda e il monitor ha cambiato risoluzione o posizione, la riposiziona
	if (out && shownGeometry != screen->geometry()) {
		shownGeometry = screen->geometry();
		out->ShowOnScreen(screen);
	}
}

void AuxBar::SetCustomName(const QString &n)
{
	customName = n.trimmed();
	UpdateTitle();
	RebuildPattern();
	emit changed();
}

void AuxBar::mouseDoubleClickEvent(QMouseEvent *e)
{
	Rename();
	QFrame::mouseDoubleClickEvent(e);
}

void AuxBar::contextMenuEvent(QContextMenuEvent *e)
{
	QMenu menu(this);
	FillMenu(&menu);
	menu.exec(e->globalPos());
}

void AuxBar::Rename()
{
	QString standard = DefaultName();
	bool ok = false;
	QString text = QInputDialog::getText(this, Tr("AuxOutputs.Bar.RenameTitle"), Tr("AuxOutputs.Bar.RenamePrompt"),
					     QLineEdit::Normal, customName.isEmpty() ? standard : customName, &ok);
	if (ok)
		SetCustomName(text.trimmed() == standard ? QString() : text);
}

AuxBar::~AuxBar()
{
	destroying = true;
	Shutdown(true);
	net.reset();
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
	if (net)
		net->SetScaleMode(scaleMode);
	if (out)
		out->SetScaleMode(scaleMode);
	if (thumbnail)
		thumbnail->SetScaleMode(scaleMode);
	emit changed();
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
	if (net) {
		// Audio come DistroAV: mix principale per Program, audio della fonte per una fonte singola,
		// niente audio per scene, Preview e nero
		AuxAudioMode audio = AuxAudioMode::None;
		if (targetType == AuxTargetType::Program)
			audio = AuxAudioMode::Program;
		else if (targetType == AuxTargetType::Source)
			audio = AuxNetOutput::AudioModeFor(s);
		net->SetScaleMode(scaleMode);
		net->SetSource(s, audio);
	}
	obs_source_release(s);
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
	EnumerateSources(scenes, inputs);

	QSignalBlocker blocker(combo);
	combo->clear();
	combo->addItem(Tr("AuxOutputs.Source.Black"), QString());
	combo->addItem(Tr("AuxOutputs.Source.Program"), QString::fromLatin1(kSpecialProgram));
	combo->addItem(Tr("AuxOutputs.Source.Preview"), QString::fromLatin1(kSpecialPreview));
	for (const auto &e : scenes)
		combo->addItem(Tr("AuxOutputs.Source.SceneFmt").arg(e.first), e.first);
	for (const auto &e : inputs)
		combo->addItem(Tr("AuxOutputs.Source.SourceFmt").arg(e.first), e.first);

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
	emit changed();
}

void AuxBar::OnToggled(bool on)
{
	if (on) {
		if (!screen) {
			UpdateLook();
			return;
		}
		wantOn = true;
		openedForIdentify = false; // da qui la finestra resta aperta anche dopo il test
		OpenOutput();
	} else {
		wantOn = false;
		StopIdentify(); // spegnere chiude anche la schermata di test
		CloseOutput(true);
	}
	UpdateLook();
	emit changed();
}

void AuxBar::OpenOutput()
{
	if (out || !screen)
		return;
	out = new AuxOutput();
	out->SetScaleMode(scaleMode);
	connect(out, &AuxOutput::dismissed, this, [this]() {
		// Esc o chiusura della finestra: uscita spenta di proposito
		wantOn = false;
		Shutdown(false);
	});
	ApplyToOutput();
	out->SetPattern(identify ? patternTex : nullptr);
	out->ShowOnScreen(screen);
	shownGeometry = screen->geometry();
}

void AuxBar::CloseOutput(bool immediate)
{
	if (!out)
		return;
	AuxOutput *o = out;
	out = nullptr;
	o->disconnect(this);
	o->SetPattern(nullptr);
	o->SetSource(nullptr);
	o->hide();
	if (immediate)
		delete o;
	else
		o->deleteLater(); // chiamato dentro un evento della finestra
}

void AuxBar::UpdateLook()
{
	{
		QSignalBlocker b4(ndiButton), b5(omtButton);
		const bool ndi = net && net->IsEnabled(AuxNet::Protocol::Ndi);
		const bool omt = net && net->IsEnabled(AuxNet::Protocol::Omt);
		ndiButton->setChecked(ndi);
		omtButton->setChecked(omt);
		// Attivata in precedenza ma il runtime non c'è: lo dice il suggerimento
		ndiButton->setToolTip(Tr(wantNdi && !ndi ? "AuxOutputs.Bar.Ndi.Missing" : "AuxOutputs.Bar.Ndi.Tooltip")
					      .arg(StreamName()));
		omtButton->setToolTip(Tr(wantOmt && !omt ? "AuxOutputs.Bar.Omt.Missing" : "AuxOutputs.Bar.Omt.Tooltip")
					      .arg(StreamName()));
		ndiButton->setEnabled(!locked);
		omtButton->setEnabled(!locked);
	}
	{
		QSignalBlocker b1(toggle), b2(idButton), b3(lockButton);
		toggle->setChecked(IsOn());
		toggle->setText(Tr(IsOn() ? "AuxOutputs.Bar.OnAir" : "AuxOutputs.Bar.Off"));
		idButton->setChecked(identify);
		lockButton->setChecked(locked);
	}
	combo->setEnabled(!locked);
	toggle->setEnabled(!locked);
	idButton->setEnabled(!locked);

	const char *color = identify ? "#f1c40f" : (IsOn() ? "#e74c3c" : "#444444");
	thumbFrame->setStyleSheet(
		QStringLiteral("QFrame#thumbFrame { border: 2px solid %1; border-radius: 4px; background: #111111; }")
			.arg(QString::fromLatin1(color)));
	thumbFrame->setToolTip(Tr(identify ? "AuxOutputs.Bar.Thumb.Identify"
					   : (IsOn() ? "AuxOutputs.Bar.Thumb.Live" : "AuxOutputs.Bar.Thumb.Standby")));
}

void AuxBar::RebuildPattern()
{
	if (!identify)
		return;
	QSize px(1920, 1080);
	QString info;
	if (isVirtual) {
		px = NetSize();
		info = Tr("AuxOutputs.Bar.NetInfo").arg(px.width()).arg(px.height());
	} else if (screen) {
		qreal dpr = screen->devicePixelRatio();
		px = QSize(int(screen->size().width() * dpr), int(screen->size().height() * dpr));
		info = QStringLiteral("%1 \u00b7 %2\u00d7%3").arg(screen->name()).arg(px.width()).arg(px.height());
	}
	QImage img = AuxMakeTestPattern(px, DefaultName(), customName, info);
	gs_texture_t *fresh = AuxCreateTexture(img);
	gs_texture_t *old = patternTex;
	patternTex = fresh;
	if (out)
		out->SetPattern(patternTex);
	if (thumbnail)
		thumbnail->SetPattern(patternTex);

	// In rete con un formato diverso dal monitor: schermata di test propria, non deformata
	gs_texture_t *oldNet = netPatternTex;
	netPatternTex = nullptr;
	const QSize ns = NetSize();
	if (!isVirtual && ns != px) {
		QString netInfo = Tr("AuxOutputs.Bar.NetInfo").arg(ns.width()).arg(ns.height());
		netPatternTex = AuxCreateTexture(AuxMakeTestPattern(ns, DefaultName(), customName, netInfo));
	}
	if (net)
		net->SetPattern(netPatternTex ? netPatternTex : patternTex);
	AuxDestroyTexture(old); // nessuno la usa più: i puntatori sono già stati sostituiti
	AuxDestroyTexture(oldNet);
}

void AuxBar::StopIdentify()
{
	identify = false;
	openedForIdentify = false;
	if (out)
		out->SetPattern(nullptr);
	if (thumbnail)
		thumbnail->SetPattern(nullptr);
	if (net)
		net->SetPattern(nullptr);
	AuxDestroyTexture(patternTex);
	patternTex = nullptr;
	AuxDestroyTexture(netPatternTex);
	netPatternTex = nullptr;
}

void AuxBar::SetIdentify(bool on)
{
	if (on == identify) {
		UpdateLook();
		return;
	}
	if (on) {
		if (locked || (!screen && !isVirtual)) {
			UpdateLook();
			return;
		}
		identify = true;
		RebuildPattern();
		if (!out && !isVirtual) {
			openedForIdentify = true; // uscita spenta: si apre solo per il test
			OpenOutput();
		}
	} else {
		bool closeAfter = openedForIdentify && !wantOn;
		StopIdentify();
		if (closeAfter)
			CloseOutput(true);
	}
	UpdateLook();
	emit changed();
}

void AuxBar::OnIdToggled(bool on)
{
	SetIdentify(on);
}

void AuxBar::SetLocked(bool on)
{
	if (on == locked) {
		UpdateLook();
		return;
	}
	locked = on;
	if (locked && identify)
		SetIdentify(false); // un'uscita bloccata non mostra il test per sbaglio
	UpdateLook();
	emit changed();
}

void AuxBar::OnLockToggled(bool on)
{
	SetLocked(on);
}

void AuxBar::SetOn(bool on)
{
	toggle->setChecked(on);
}

void AuxBar::SetThumbRefresh(AuxThumbRefresh m)
{
	if (thumbnail)
		thumbnail->SetRefreshMode(m);
}

void AuxBar::Shutdown(bool immediate)
{
	StopIdentify();
	CloseOutput(immediate);
	if (net)
		net->Stop(); // i desideri (wantNdi/wantOmt) restano: si salvano e si ripristinano
	UpdateLook();
	if (!destroying)
		emit changed();
}

QString AuxBar::DisplayName() const
{
	return customName.isEmpty() ? DefaultName() : customName;
}

QString AuxBar::MonitorName() const
{
	return screen ? screen->name() : QString();
}

QString AuxBar::Resolution() const
{
	if (isVirtual) {
		QSize c = NetSize();
		return QStringLiteral("%1x%2").arg(c.width()).arg(c.height());
	}
	if (!screen)
		return QString();
	qreal dpr = screen->devicePixelRatio();
	return QStringLiteral("%1x%2").arg(int(screen->size().width() * dpr)).arg(int(screen->size().height() * dpr));
}

// Seleziona la sorgente come se l'utente la scegliesse dal menu.
bool AuxBar::SelectSource(const QString &data)
{
	int idx = combo->findData(data);
	if (idx < 0)
		return false;
	combo->setCurrentIndex(idx);
	return true;
}

// ---- uscite di rete

QString AuxBar::SetNetwork(AuxNet::Protocol p, bool on, bool interactive)
{
	const bool isNdi = p == AuxNet::Protocol::Ndi;
	if (locked) {
		UpdateLook();
		return QStringLiteral("Output locked");
	}
	if (!net->SetEnabled(p, on)) { // solo accendendo: runtime NDI o processore non adatto
		UpdateLook();
		if (interactive)
			ShowNetMissing(p);
		return isNdi ? QStringLiteral("NDI runtime not installed")
			     : QStringLiteral("OMT not supported by this CPU");
	}
	(isNdi ? wantNdi : wantOmt) = on;
	UpdateLook();
	emit changed();
	return QString();
}

void AuxBar::RestoreNetwork(bool ndi, bool omt)
{
	wantNdi = ndi;
	wantOmt = omt;
	if (ndi && !net->SetEnabled(AuxNet::Protocol::Ndi, true))
		obs_log(LOG_WARNING, "%s: uscita NDI non avviata, runtime NDI non installato",
			StreamName().toUtf8().constData());
	if (omt && !net->SetEnabled(AuxNet::Protocol::Omt, true))
		obs_log(LOG_WARNING, "%s: uscita OMT non avviata, il processore non è adatto",
			StreamName().toUtf8().constData());
	UpdateLook();
}

void AuxBar::OnNetToggled(AuxNet::Protocol p, bool on)
{
	SetNetwork(p, on, true);
}

// Promemoria quando si attiva un'uscita senza la libreria necessaria
void AuxBar::ShowNetMissing(AuxNet::Protocol p)
{
	QMessageBox box(this);
	box.setIcon(QMessageBox::Warning);
	if (p == AuxNet::Protocol::Ndi) {
		box.setWindowTitle(Tr("AuxOutputs.Net.NdiMissing.Title"));
		box.setText(Tr("AuxOutputs.Net.NdiMissing.Text"));
		box.setInformativeText(Tr("AuxOutputs.Net.NdiMissing.Info"));
		QPushButton *download =
			box.addButton(Tr("AuxOutputs.Net.NdiMissing.Download"), QMessageBox::ActionRole);
		box.addButton(QMessageBox::Close);
		box.exec();
		if (box.clickedButton() == download)
			QDesktopServices::openUrl(QUrl(QString::fromLatin1(AuxNet::NdiDownloadUrl())));
	} else {
		box.setWindowTitle(Tr("AuxOutputs.Net.OmtMissing.Title"));
		box.setText(Tr("AuxOutputs.Net.OmtMissing.Text"));
		box.addButton(QMessageBox::Close);
		box.exec();
	}
}

// ---- titolo

AuxTitle::AuxTitle(QWidget *parent) : QWidget(parent)
{
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void AuxTitle::SetText(const QString &n, const QString &i)
{
	name = n;
	info = i;
	setToolTip(i.isEmpty() ? n : n + QStringLiteral("  \u00b7  ") + i);
	updateGeometry();
	update();
}

QSize AuxTitle::sizeHint() const
{
	QFont bold = font();
	bold.setBold(true);
	int w = QFontMetrics(bold).horizontalAdvance(name) + QFontMetrics(font()).horizontalAdvance(info) + 16;
	return QSize(w, fontMetrics().height() + 2);
}

QSize AuxTitle::minimumSizeHint() const
{
	return QSize(40, fontMetrics().height() + 2);
}

void AuxTitle::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	QFont bold = font();
	bold.setBold(true);
	const int h = height();
	int x = 0;

	p.setFont(bold);
	QFontMetrics fmb(bold);
	QString n = fmb.elidedText(name, Qt::ElideRight, width());
	p.setPen(palette().color(QPalette::WindowText));
	p.drawText(QRect(0, 0, width(), h), Qt::AlignVCenter | Qt::AlignLeft, n);
	x = fmb.horizontalAdvance(n);

	if (info.isEmpty() || n != name)
		return;
	p.setFont(font());
	QFontMetrics fm(font());
	const QString sep = QStringLiteral("  \u00b7  ");
	int room = width() - x;
	if (room <= fm.horizontalAdvance(sep) + fm.horizontalAdvance(QStringLiteral("\u2026")) * 2)
		return;
	QString rest = fm.elidedText(sep + info, Qt::ElideRight, room);
	QColor dim = palette().color(QPalette::WindowText);
	dim.setAlphaF(0.55);
	p.setPen(dim);
	p.drawText(QRect(x, 0, room, h), Qt::AlignVCenter | Qt::AlignLeft, rest);
}

// ---- menu ⋯ (anche con il clic destro)

QSize AuxBar::NetSize() const
{
	if (netRes.width() > 0 && netRes.height() > 0)
		return netRes;
	if (netRes.width() < 0 && screen) {
		qreal dpr = screen->devicePixelRatio();
		return QSize(int(screen->size().width() * dpr), int(screen->size().height() * dpr));
	}
	return CanvasSize();
}

void AuxBar::SetNetResolution(const QSize &setting)
{
	QSize s = setting;
	if (s.width() < 0 && isVirtual) // le aux di rete non hanno un monitor da copiare
		s = QSize(0, 0);
	if (s == netRes)
		return;
	netRes = s;
	ApplyNetResolution();
	emit changed();
}

void AuxBar::ApplyNetResolution()
{
	const bool fixed = netRes.width() != 0;
	const QSize px = NetSize();
	if (net)
		net->SetResolution(fixed ? (uint32_t)px.width() : 0, fixed ? (uint32_t)px.height() : 0);
	if (isVirtual) {
		UpdateScreenInfo();
		UpdateTitle();
		ApplyThumbSize();
	}
	if (identify)
		RebuildPattern();
}

void AuxBar::FillMenu(QMenu *menu)
{
	menu->clear();

	QMenu *scale = menu->addMenu(Tr("AuxOutputs.Bar.Menu.Scale"));
	scale->setEnabled(!locked);
	const struct {
		AuxScaleMode mode;
		const char *key;
	} modes[] = {{AuxScaleMode::Fit, "AuxOutputs.Scale.Fit"},
		     {AuxScaleMode::Fill, "AuxOutputs.Scale.Fill"},
		     {AuxScaleMode::Stretch, "AuxOutputs.Scale.Stretch"},
		     {AuxScaleMode::Center, "AuxOutputs.Scale.Center"}};
	for (const auto &m : modes) {
		QAction *a = scale->addAction(Tr(m.key));
		a->setCheckable(true);
		a->setChecked(scaleMode == m.mode);
		const AuxScaleMode mode = m.mode;
		connect(a, &QAction::triggered, this, [this, mode]() { SetScaleMode(mode); });
	}

	QMenu *res = menu->addMenu(Tr("AuxOutputs.Bar.Menu.NetRes"));
	res->setEnabled(!locked);
	res->setToolTipsVisible(true);
	bool matched = false;
	auto addRes = [&](const QString &label, const QSize &setting) {
		QAction *a = res->addAction(label);
		a->setCheckable(true);
		const bool on = netRes == setting;
		a->setChecked(on);
		matched = matched || on;
		connect(a, &QAction::triggered, this, [this, setting]() { SetNetResolution(setting); });
	};
	const QSize canvas = CanvasSize();
	addRes(Tr("AuxOutputs.Bar.NetRes.Canvas").arg(canvas.width()).arg(canvas.height()), QSize(0, 0));
	if (!isVirtual && screen) {
		qreal dpr = screen->devicePixelRatio();
		addRes(Tr("AuxOutputs.Bar.NetRes.Monitor")
			       .arg(int(screen->size().width() * dpr))
			       .arg(int(screen->size().height() * dpr)),
		       QSize(-1, -1));
	}
	res->addSeparator();
	for (const QSize &s : {QSize(3840, 2160), QSize(1920, 1080), QSize(1280, 720)})
		addRes(QStringLiteral("%1 \u00d7 %2").arg(s.width()).arg(s.height()), s);
	res->addSeparator();
	for (const QSize &s : {QSize(1080, 1920), QSize(2160, 3840)})
		addRes(Tr("AuxOutputs.Bar.NetRes.Vertical").arg(s.width()).arg(s.height()), s);
	res->addSeparator();
	QAction *custom = res->addAction(
		matched ? Tr("AuxOutputs.Bar.NetRes.Custom")
			: Tr("AuxOutputs.Bar.NetRes.CustomCurrent").arg(netRes.width()).arg(netRes.height()));
	custom->setCheckable(true);
	custom->setChecked(!matched);
	connect(custom, &QAction::triggered, this, &AuxBar::ChooseCustomNetResolution);

	menu->addSeparator();
	connect(menu->addAction(Tr("AuxOutputs.Bar.Menu.Rename")), &QAction::triggered, this, &AuxBar::Rename);
	if (isVirtual) {
		menu->addSeparator();
		connect(menu->addAction(Tr("AuxOutputs.Bar.Menu.RemoveNet")), &QAction::triggered, this,
			[this]() { emit removeRequested(this); });
	}
}

void AuxBar::ChooseCustomNetResolution()
{
	const QSize cur = NetSize();
	bool ok = false;
	QString text = QInputDialog::getText(this, Tr("AuxOutputs.Bar.NetRes.CustomTitle"),
					     Tr("AuxOutputs.Bar.NetRes.CustomPrompt"), QLineEdit::Normal,
					     QStringLiteral("%1x%2").arg(cur.width()).arg(cur.height()), &ok);
	if (!ok)
		return;
	static const QRegularExpression re(QStringLiteral("^\\s*(\\d{2,5})\\s*[x\u00d7X*]\\s*(\\d{2,5})\\s*$"));
	QRegularExpressionMatch m = re.match(text);
	int w = m.hasMatch() ? m.captured(1).toInt() : 0;
	int h = m.hasMatch() ? m.captured(2).toInt() : 0;
	if (w < 16 || h < 16 || w > 8192 || h > 8192) {
		QMessageBox::warning(this, Tr("AuxOutputs.Bar.NetRes.CustomTitle"),
				     Tr("AuxOutputs.Bar.NetRes.Invalid"));
		return;
	}
	// Misure pari: alcuni ricevitori e codec non accettano righe o colonne dispari
	SetNetResolution(QSize(w & ~1, h & ~1));
}
