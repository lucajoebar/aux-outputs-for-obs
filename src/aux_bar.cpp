#include "aux_bar.hpp"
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
	title = new QLabel(this);
	UpdateScreenInfo();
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
	scaleCombo->addItem(Tr("AuxOutputs.Scale.Fit"), int(AuxScaleMode::Fit));
	scaleCombo->addItem(Tr("AuxOutputs.Scale.Fill"), int(AuxScaleMode::Fill));
	scaleCombo->addItem(Tr("AuxOutputs.Scale.Stretch"), int(AuxScaleMode::Stretch));
	scaleCombo->addItem(Tr("AuxOutputs.Scale.Center"), int(AuxScaleMode::Center));
	scaleCombo->setToolTip(Tr("AuxOutputs.Scale.Tooltip"));

	toggle = new QPushButton(Tr("AuxOutputs.Bar.Off"), this);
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
	QString name = customName.isEmpty() ? Tr("AuxOutputs.Bar.DefaultName").arg(num) : customName;
	title->setText(name + QStringLiteral("  ·  ") + screenInfo);
	title->setToolTip(Tr("AuxOutputs.Bar.RenameTooltip"));
}

void AuxBar::UpdateScreenInfo()
{
	if (!screen)
		return; // monitor scomparso: resta l'ultima descrizione
	qreal dpr = screen->devicePixelRatio();
	screenInfo = QStringLiteral("%1  (%2×%3)")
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
	if (screen) {
		qreal mw = screen->size().width();
		qreal mh = screen->size().height();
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
	emit changed();
}

void AuxBar::mouseDoubleClickEvent(QMouseEvent *e)
{
	QString standard = Tr("AuxOutputs.Bar.DefaultName").arg(num);
	bool ok = false;
	QString text = QInputDialog::getText(
		this, Tr("AuxOutputs.Bar.RenameTitle"),
		Tr("AuxOutputs.Bar.RenamePrompt"), QLineEdit::Normal,
		customName.isEmpty() ? standard : customName, &ok);
	if (ok)
		SetCustomName(text.trimmed() == standard ? QString() : text);
	QFrame::mouseDoubleClickEvent(e);
}

AuxBar::~AuxBar()
{
	destroying = true;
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
	emit changed();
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
		shownGeometry = screen->geometry();
		toggle->setText(Tr("AuxOutputs.Bar.OnAir"));
		if (thumbFrame) {
			thumbFrame->setStyleSheet(QStringLiteral(
				"QFrame#thumbFrame { border: 2px solid #e74c3c; border-radius: 4px; background: #111111; }"));
			thumbFrame->setToolTip(Tr("AuxOutputs.Bar.Thumb.Live"));
		}
	} else {
		wantOn = false;
		Shutdown(true);
	}
	emit changed();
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
	toggle->setText(Tr("AuxOutputs.Bar.Off"));
	if (thumbFrame) {
		thumbFrame->setStyleSheet(QStringLiteral(
			"QFrame#thumbFrame { border: 2px solid #444444; border-radius: 4px; background: #111111; }"));
		thumbFrame->setToolTip(Tr("AuxOutputs.Bar.Thumb.Standby"));
	}
	if (!destroying)
		emit changed();
}

QString AuxBar::DisplayName() const
{
	return customName.isEmpty() ? Tr("AuxOutputs.Bar.DefaultName").arg(num) : customName;
}

QString AuxBar::MonitorName() const
{
	return screen ? screen->name() : QString();
}

QString AuxBar::Resolution() const
{
	if (!screen)
		return QString();
	qreal dpr = screen->devicePixelRatio();
	return QStringLiteral("%1x%2")
		.arg(int(screen->size().width() * dpr))
		.arg(int(screen->size().height() * dpr));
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

