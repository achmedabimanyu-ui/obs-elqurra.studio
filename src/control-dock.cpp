#include "control-dock.hpp"
#include "voice-filter.hpp"
#include "voice-fx.hpp"
#include <obs-module.h>
#include <util/util.hpp>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStyle>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <vector>

static constexpr int STOP_LOCK_MS = 1500;
static constexpr int WIDE_DOCK = 560;    /* mulai lebar ini, kamera dan output berdampingan */
static constexpr int COMPACT_DOCK = 270; /* di bawah lebar ini, tombol output cukup ikon */
static constexpr int SOURCE_WIDTH = 135; /* lebar nyaman satu kamera */
static constexpr int ROW_GAP = 3;
static constexpr int SOURCE_TIGHT = 100; /* lebar paling sempit, dipakai kalau tidak muat ke bawah */

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

static QString prettySize(qint64 bytes)
{
	const double mb = bytes / 1048576.0;
	return mb < 1000 ? QString::number(mb, 'f', mb < 10 ? 1 : 0) + " MB"
			 : QString::number(mb / 1024.0, 'f', mb < 102400 ? 1 : 0) + " GB";
}

static void setProp(QWidget *w, const char *name, const QVariant &value)
{
	if (w->property(name) == value)
		return;
	w->setProperty(name, value);
	w->style()->unpolish(w);
	w->style()->polish(w);
}

/* Ikon digambar sendiri supaya sama di semua versi dan tema OBS. */
enum class Glyph { Folder, Gear, Sliders, Phone };

static QIcon barIcon(Glyph glyph, const QColor &color)
{
	QPixmap pm(64, 64);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	QPainterPath path;
	if (glyph == Glyph::Sliders) {
		/* Tiga jalur dengan tuas di tinggi berbeda, seperti mixer */
		const double knobAt[3] = {40, 20, 34};
		for (int i = 0; i < 3; i++) {
			const double x = 13 + i * 19;
			path.addRoundedRect(x - 2.5, 6, 5, 52, 2.5, 2.5);
			QPainterPath handle;
			handle.addRoundedRect(x - 8, knobAt[i] - 5, 16, 11, 4, 4);
			path = path.united(handle);
		}
	} else if (glyph == Glyph::Phone) {
		path.addRoundedRect(16, 4, 32, 56, 7, 7);
		QPainterPath inside;
		inside.addRoundedRect(21, 11, 22, 35, 2, 2);
		inside.addEllipse(QPointF(32, 53), 3, 3);
		path = path.subtracted(inside);
	} else if (glyph == Glyph::Gear) {
		QPolygonF teeth;
		for (int i = 0; i < 32; i++) {
			const double r = (i % 4 == 1 || i % 4 == 2) ? 29 : 21;
			const double a = (i + 0.5) * 2 * 3.14159265358979 / 32;
			teeth << QPointF(32 + r * std::cos(a), 32 + r * std::sin(a));
		}
		path.addPolygon(teeth);
		path.closeSubpath();
		QPainterPath hole;
		hole.addEllipse(QPointF(32, 32), 9, 9);
		path = path.subtracted(hole);
	} else {
		path.addRoundedRect(5, 12, 28, 20, 5, 5);
		QPainterPath front;
		front.addRoundedRect(5, 19, 54, 35, 6, 6);
		path = path.united(front);
	}
	p.drawPath(path);
	return QIcon(pm);
}

static QComboBox *combo(const char *accessible)
{
	auto *box = new QComboBox;
	box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	box->setMinimumContentsLength(4);
	box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	box->setAccessibleName(T(accessible));
	return box;
}

static QLabel *label(const QString &text, const char *objectName)
{
	auto *l = new QLabel(text);
	l->setObjectName(objectName);
	return l;
}

/* ---- ElideLabel ---- */

void ElideLabel::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setPen(palette().color(foregroundRole()));
	p.setFont(font());
	const int room = contentsRect().width();
	const bool full = brief.isEmpty() || fontMetrics().horizontalAdvance(text()) <= room;
	p.drawText(contentsRect(), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
		   fontMetrics().elidedText(full ? text() : brief, Qt::ElideRight, room));
}

/* ---- SourceRow ---- */

SourceRow::SourceRow(const QString &uuid_, QWidget *parent) : QFrame(parent), uuid(uuid_)
{
	setObjectName("bsRow");
	setCursor(Qt::PointingHandCursor);
	/* Lebar dibagi rata oleh grid, tidak tergantung panjang nama. */
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	setMinimumWidth(80);
	check = new QCheckBox(this);
	check->setAttribute(Qt::WA_TransparentForMouseEvents);
	name = new ElideLabel(this);
	name->setObjectName("bsRowName");
	mark = new QLabel(this);
	mark->setObjectName("bsMark");
	mark->hide();

	auto *row = new QHBoxLayout(this);
	row->setContentsMargins(7, 4, 7, 4);
	row->setSpacing(5);
	row->addWidget(check);
	row->addWidget(name, 1);
	row->addWidget(mark);
	connect(check, &QCheckBox::toggled, this, [this](bool on) {
		setProp(this, "picked", on);
		emit toggled(on);
	});
}

void SourceRow::setName(const QString &title, const QString &brief)
{
	name->setText(title);
	name->brief = brief;
	name->update();
	check->setAccessibleName(title);
}

void SourceRow::setInfo(const IsoInfo &info, const QString &detail, bool hasPicture)
{
	QString tip = name->text() + "\n" + detail;
	QString text, state;
	switch (info.status) {
	case IsoStatus::Recording:
		text = "●";
		state = info.skippedFrames ? "warn" : "recording";
		tip += "\n" + T("Status.Recording") + " · " + prettySize((qint64)info.bytes);
		if (info.fellBack)
			tip += " · " + T("Row.Fallback");
		if (info.skippedFrames)
			tip += " · " + T("Row.Skipped").arg(info.skippedFrames);
		break;
	case IsoStatus::Saving:
		text = "…";
		state = "warn";
		tip += "\n" + T("Status.Saving");
		break;
	case IsoStatus::Error:
		text = T("Status.Error");
		state = "error";
		tip += "\n" + info.error;
		break;
	case IsoStatus::Standby:
		if (!hasPicture) {
			text = "!";
			state = "warn";
		}
		break;
	}
	mark->setText(text);
	mark->setVisible(!text.isEmpty());
	setProp(mark, "state", state);
	setProp(this, "failed", info.status == IsoStatus::Error);
	setToolTip(tip);
	check->setAccessibleDescription(tip);
}

void SourceRow::setLocked(bool on)
{
	locked = on;
	check->setEnabled(!on);
	setCursor(on ? Qt::ArrowCursor : Qt::PointingHandCursor);
}

void SourceRow::mouseReleaseEvent(QMouseEvent *e)
{
	if (!locked && e->button() == Qt::LeftButton && rect().contains(e->pos()))
		check->toggle();
}

/* ---- OutputRow ---- */

/* Satu output layar. Baris ini tampil di halaman utama (nama, scene, tombol);
 * nama dan layarnya diatur di `setup`, baris pasangannya di halaman pengaturan. */
class OutputRow : public QFrame {
public:
	OutputRow()
	{
		setObjectName("bsOutput");
		nameLabel = new ElideLabel;
		nameLabel->setObjectName("bsRowName");
		nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		nameLabel->setMinimumWidth(48);
		sceneBox = combo("Display.Scene");
		sceneBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		sceneBox->setMinimumWidth(70);
		toggle = new QPushButton;
		toggle->setObjectName("bsDisplayButton");
		toggle->setFocusPolicy(Qt::TabFocus);
		toggle->setCursor(Qt::PointingHandCursor);
		auto *line = new QHBoxLayout(this);
		line->setContentsMargins(7, 0, 0, 0);
		line->setSpacing(6);
		line->addWidget(nameLabel, 2);
		line->addWidget(sceneBox, 3);
		line->addWidget(toggle);

		setup = new QWidget;
		nameEdit = new QLineEdit;
		nameEdit->setMaxLength(40);
		nameEdit->setToolTip(T("Output.Rename"));
		nameEdit->setAccessibleName(T("Output.Name"));
		nameEdit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		nameEdit->setMinimumWidth(70);
		screenBox = combo("Display.Screen");
		screenBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		screenBox->setMinimumWidth(90);
		line = new QHBoxLayout(setup);
		line->setContentsMargins(0, 0, 0, 0);
		line->setSpacing(6);
		line->addWidget(nameEdit, 2);
		line->addWidget(screenBox, 3);
	}

	QString sceneUuid;  /* scene yang dipilih */
	QString screenName; /* layar yang dipilih */
	QString shownOn;    /* layar tempat output ini sedang tayang, kosong kalau mati */
	ElideLabel *nameLabel;
	QComboBox *sceneBox, *screenBox;
	QPushButton *toggle;
	QWidget *setup;
	QLineEdit *nameEdit;
};

/* Satu pembicara: mic dan scene-nya. Garis kiri menyala saat mic itu bersuara. */
class TalkerRow : public QFrame {
public:
	TalkerRow()
	{
		setObjectName("bsOutput");
		micBox = combo("Talk.Mic");
		sceneBox = combo("Display.Scene");
		auto *line = new QHBoxLayout(this);
		line->setContentsMargins(7, 0, 0, 0);
		line->setSpacing(6);
		for (QComboBox *box : {micBox, sceneBox}) {
			box->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			box->setMinimumWidth(80);
			line->addWidget(box, 1);
		}
	}
	QComboBox *micBox, *sceneBox;
};

/* ---- ControlDock ---- */

ControlDock::ControlDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("ElQurraStudio");
}

void ControlDock::init()
{
	buildUi();
	applyStyle();
	applyOutputs(settings.outputs);

	refreshTimer.setSingleShot(true);
	refreshTimer.setInterval(120);
	connect(&refreshTimer, &QTimer::timeout, this, &ControlDock::refreshAll);
	saveTimer.setSingleShot(true);
	saveTimer.setInterval(600);
	connect(&saveTimer, &QTimer::timeout, this, [this] {
		settings.outputs = rowsAsOutputs();
		obs_frontend_save();
	});
	ticker.setInterval(1000);
	connect(&ticker, &QTimer::timeout, this, &ControlDock::watchLoad);
	connect(&ticker, &QTimer::timeout, this, &ControlDock::tick);
	ticker.start();

	connect(&recorder, &IsoRecorder::changed, this, &ControlDock::syncState);
	connect(&recorder, &IsoRecorder::diskFull, this, [this] { showMessage(T("Msg.DiskFull"), true); });
	connect(&recorder, &IsoRecorder::finished, this, [this](int saved, const QStringList &problems) {
		if (!problems.isEmpty())
			showMessage(T("Msg.SavedSome").arg(saved) + "\n" + problems.join("\n"), true);
		else
			showMessage(T("Msg.Saved").arg(saved), false);
	});
	levelTimer.setInterval(100);
	connect(&levelTimer, &QTimer::timeout, this, &ControlDock::showLevels);
	levelTimer.start();
	connect(&autoSwitch, &AutoSwitch::changed, this, &ControlDock::syncState);
	connect(&autoSwitch, &AutoSwitch::takenOver, this, [this] { showMessage(T("Talk.TakenOver"), false); });
	connect(&router, &HdmiRouter::changed, this, &ControlDock::syncState);
	connect(&router, &HdmiRouter::screenLost, this, [this] { showMessage(T("Msg.ScreenLost"), true); });
	connect(qGuiApp, &QGuiApplication::screenAdded, this, &ControlDock::scheduleRefresh);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, &ControlDock::scheduleRefresh);

	remote.addPanel = [this](QJsonObject &root) { remoteState(root); };
	remote.doPanel = [this](const QJsonObject &command) { remoteDo(command); };
	remote.soundChanged = [this] {
		scheduleSave();
		if (studio)
			studio->reload();
	};
	connect(&remote.server, &RemoteServer::changed, this, [this] {
		if (!closed)
			setProp(remoteButton, "live", remote.server.active());
	});

	signal_handler_t *sh = obs_get_signal_handler();
	signal_handler_connect(sh, "source_create", onSourceSignal, this);
	signal_handler_connect(sh, "source_rename", onSourceSignal, this);
	signal_handler_connect(sh, "source_remove", onSourceRemove, this);
}

ControlDock::~ControlDock()
{
	shutdown();
}

void ControlDock::shutdown()
{
	if (closed || !scroll)
		return;
	closed = true;
	ticker.stop();
	refreshTimer.stop();
	saveTimer.stop();
	levelTimer.stop();
	remote.server.stop();
	if (remoteWindow)
		remoteWindow->hide();
	if (studio)
		studio->hide();
	autoSwitch.stop();
	signal_handler_t *sh = obs_get_signal_handler();
	signal_handler_disconnect(sh, "source_create", onSourceSignal, this);
	signal_handler_disconnect(sh, "source_rename", onSourceSignal, this);
	signal_handler_disconnect(sh, "source_remove", onSourceRemove, this);
	recorder.stopSync();
	router.shutdown();
	for (OutputRow *row : outputRows)
		row->shownOn.clear();
}

QWidget *ControlDock::buildMainPage()
{
	auto *page = new QWidget;
	auto *column = new QVBoxLayout(page);
	column->setContentsMargins(0, 0, 0, 0);
	split = new QBoxLayout(QBoxLayout::TopToBottom);
	split->setSpacing(9);
	column->addLayout(split);
	column->addStretch(1);

	auto section = [this](const char *title, QLabel *note, QWidget *extra) {
		auto *w = new QWidget;
		auto *l = new QVBoxLayout(w);
		l->setContentsMargins(0, 0, 0, 0);
		l->setSpacing(4);
		auto *head = new QHBoxLayout;
		head->setSpacing(8);
		head->addWidget(label(T(title), "bsTitle"));
		head->addWidget(note, 1);
		head->addWidget(extra);
		l->addLayout(head);
		split->addWidget(w, 1);
		return l;
	};

	/* Kamera yang direkam */
	diskLabel = new ElideLabel;
	diskLabel->setObjectName("bsSub");
	allButton = new QToolButton;
	allButton->setObjectName("bsLink");
	allButton->setCursor(Qt::PointingHandCursor);
	QVBoxLayout *l = section("Iso.Title", diskLabel, allButton);
	emptyLabel = label(T("Iso.Empty"), "bsSub");
	emptyLabel->setWordWrap(true);
	l->addWidget(emptyLabel);
	rowsLayout = new QGridLayout;
	rowsLayout->setSpacing(ROW_GAP);
	l->addLayout(rowsLayout);
	l->addStretch(0);

	/* Output layar */
	liveLabel = label("", "bsLive");
	autoButton = new QToolButton;
	autoButton->setObjectName("bsAuto");
	autoButton->setToolTip(T("Talk.Tip"));
	autoButton->setCursor(Qt::PointingHandCursor);
	autoButton->setFocusPolicy(Qt::TabFocus);
	l = section("Output.Title", liveLabel, autoButton);
	outputsLayout = new QVBoxLayout;
	outputsLayout->setSpacing(ROW_GAP);
	l->addLayout(outputsLayout);
	l->addStretch(0);
	return page;
}

/* Hal yang diatur sekali per acara, dipisah dari yang dipakai saat acara berjalan. */
QWidget *ControlDock::buildSetupPage()
{
	auto *page = new QWidget;
	auto *column = new QVBoxLayout(page);
	column->setContentsMargins(0, 0, 0, 0);
	column->setSpacing(7);

	auto *head = new QHBoxLayout;
	head->setSpacing(0);
	auto *back = new QToolButton;
	back->setObjectName("bsLink");
	back->setText("‹ " + T("Setup.Back"));
	back->setToolTip(T("Setup.Back"));
	back->setAccessibleName(T("Setup.Back"));
	back->setCursor(Qt::PointingHandCursor);
	connect(back, &QToolButton::clicked, this, [this] { showSetup(false); });
	head->addWidget(back);
	head->addStretch(1);
	auto tab = [this, head](const char *key) {
		const int index = tabs.size();
		auto *b = new QToolButton;
		b->setObjectName("bsTab");
		b->setText(T(key));
		b->setCheckable(true);
		b->setCursor(Qt::PointingHandCursor);
		connect(b, &QToolButton::clicked, this, [this, index] { showSetupTab(index); });
		tabs << b;
		head->addWidget(b);
	};
	for (const char *key : {"Setup.Screens", "Setup.Talk", "Setup.Recording"})
		tab(key);
	column->addLayout(head);

	/* Tab Layar: jumlah, lalu nama dan layar tiap output */
	auto *screensTab = new QWidget;
	auto *screens = new QVBoxLayout(screensTab);
	screens->setContentsMargins(0, 0, 0, 0);
	screens->setSpacing(4);
	outputCountSpin = new QSpinBox;
	outputCountSpin->setRange(Settings::OUTPUT_MIN, Settings::OUTPUT_MAX);
	outputCountSpin->setAccessibleName(T("Output.Count"));
	outputCountSpin->setToolTip(T("Output.CountTip"));
	auto *countRow = new QHBoxLayout;
	countRow->addWidget(label(T("Output.Count"), "bsField"), 1);
	countRow->addWidget(outputCountSpin);
	screens->addLayout(countRow);
	setupOutputsLayout = new QVBoxLayout;
	setupOutputsLayout->setSpacing(4);
	screens->addLayout(setupOutputsLayout);

	/* Tab Rekaman */
	auto *recordingTab = new QWidget;
	auto *form = new QFormLayout(recordingTab);
	form->setContentsMargins(0, 0, 0, 0);
	form->setHorizontalSpacing(8);
	form->setVerticalSpacing(4);
	form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	guideBox = combo("Settings.Guide");
	guideBox->setToolTip(T("Settings.GuideTip"));
	encoderBox = combo("Settings.Encoder");
	qualityBox = combo("Settings.Quality");
	qualityBox->addItem(T("Quality.Small"), "small");
	qualityBox->addItem(T("Quality.Balanced"), "balanced");
	qualityBox->addItem(T("Quality.High"), "high");
	diskSpin = new QSpinBox;
	diskSpin->setRange(1, 500);
	diskSpin->setSuffix(" GB");
	diskSpin->setAccessibleName(T("Settings.MinDisk"));
	diskSpin->setToolTip(T("Settings.MinDiskTip"));
	folderLabel = new ElideLabel;
	folderLabel->setObjectName("bsFolder");
	folderButton = new QPushButton(T("Settings.Change"));
	auto *folderRow = new QHBoxLayout;
	folderRow->setSpacing(6);
	folderRow->addWidget(folderLabel, 1);
	folderRow->addWidget(folderButton);
	form->addRow(label(T("Settings.Folder"), "bsField"), folderRow);
	form->addRow(label(T("Settings.Guide"), "bsField"), guideBox);
	form->addRow(label(T("Settings.Quality"), "bsField"), qualityBox);
	form->addRow(label(T("Settings.Encoder"), "bsField"), encoderBox);
	form->addRow(label(T("Settings.MinDisk"), "bsField"), diskSpin);
	tabPages = {screensTab, buildTalkTab(), recordingTab};
	for (QWidget *p : tabPages)
		column->addWidget(p);
	column->addStretch(1);
	return page;
}

QWidget *ControlDock::buildTalkTab()
{
	auto *page = new QWidget;
	auto *l = new QVBoxLayout(page);
	l->setContentsMargins(0, 0, 0, 0);
	l->setSpacing(4);
	auto field = [l](const char *key, const char *tip, std::initializer_list<QWidget *> boxes, int stretch) {
		auto *row = new QHBoxLayout;
		row->setSpacing(6);
		auto *text = new ElideLabel(T(key));
		text->setObjectName("bsField");
		text->setToolTip(T(tip));
		row->addWidget(text, 1);
		for (QWidget *w : boxes) {
			w->setToolTip(T(tip));
			w->setAccessibleName(T(key));
			row->addWidget(w, stretch);
		}
		l->addLayout(row);
	};
	talkerCountSpin = new QSpinBox;
	talkerCountSpin->setRange(TalkCfg::TALKER_MIN, TalkCfg::TALKER_MAX);
	field("Talk.Count", "Talk.CountTip", {talkerCountSpin}, 0);
	talkLayout = new QVBoxLayout;
	talkLayout->setSpacing(4);
	l->addLayout(talkLayout);
	wideBox = combo("Talk.Wide");
	field("Talk.Wide", "Talk.WideTip", {wideBox}, 1);
	auto seconds = [](double from, double to, double step) {
		auto *spin = new QDoubleSpinBox;
		spin->setRange(from, to);
		spin->setSingleStep(step);
		spin->setDecimals(1);
		spin->setSuffix(" " + T("Talk.Seconds"));
		return spin;
	};
	holdSpin = seconds(0.2, 3, 0.1);
	shotSpin = seconds(1, 30, 0.5);
	field("Talk.Hold", "Talk.HoldTip", {holdSpin}, 0);
	field("Talk.Shot", "Talk.ShotTip", {shotSpin}, 0);
	return page;
}

void ControlDock::buildUi()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	/* Scroll hanya jaring pengaman kalau kamera atau output sangat banyak. */
	scroll = new QScrollArea;
	scroll->setObjectName("bsScroll");
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *body = new QWidget;
	body->setObjectName("bsBody");
	auto *column = new QVBoxLayout(body);
	column->setContentsMargins(8, 6, 8, 6);
	column->setSpacing(0);
	mainPage = buildMainPage();
	setupPage = buildSetupPage();
	setupPage->hide();
	column->addWidget(mainPage);
	column->addWidget(setupPage);
	scroll->setWidget(body);
	outer->addWidget(scroll, 1);

	/* Bilah bawah: selalu terlihat */
	bar = new QFrame;
	bar->setObjectName("bsBar");
	auto *barLayout = new QVBoxLayout(bar);
	barLayout->setContentsMargins(8, 6, 8, 6);
	/* Pesan melayang di atas isi, supaya susunan panel tidak bergeser. */
	messageLabel = label("", "bsMessage");
	messageLabel->setParent(scroll);
	messageLabel->setWordWrap(true);
	messageLabel->setCursor(Qt::PointingHandCursor);
	messageLabel->setToolTip(T("Msg.Dismiss"));
	messageLabel->installEventFilter(this);
	messageLabel->hide();
	auto *actions = new QHBoxLayout;
	actions->setSpacing(4);
	recordButton = new QPushButton;
	recordButton->setObjectName("bsRecordButton");
	recordButton->setCursor(Qt::PointingHandCursor);
	recordButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	recordButton->setFocusPolicy(Qt::TabFocus);
	auto iconButton = [](const QString &tip) {
		auto *b = new QToolButton;
		b->setObjectName("bsIcon");
		b->setIconSize({18, 18});
		b->setFocusPolicy(Qt::TabFocus);
		b->setToolTip(tip);
		b->setAccessibleName(tip);
		b->setCursor(Qt::PointingHandCursor);
		return b;
	};
	soundButton = iconButton(T("Studio.Open"));
	remoteButton = iconButton(T("Remote.Open"));
	openFolderButton = iconButton(T("Bar.OpenFolder"));
	settingsButton = iconButton(T("Settings.Title"));
	settingsButton->setCheckable(true);
	actions->addWidget(recordButton, 1);
	actions->addWidget(soundButton);
	actions->addWidget(remoteButton);
	actions->addWidget(openFolderButton);
	actions->addWidget(settingsButton);
	barLayout->addLayout(actions);
	outer->addWidget(bar);
	showSetupTab(0);

	/* Roda mouse di atas kotak pilihan tidak boleh mengganti nilai, apalagi scene yang sedang tayang. */
	for (QWidget *w : std::initializer_list<QWidget *>{guideBox, encoderBox, qualityBox, diskSpin, outputCountSpin,
							    talkerCountSpin, wideBox, holdSpin, shotSpin})
		w->installEventFilter(this);

	/* Interaksi */
	connect(recordButton, &QPushButton::clicked, this, &ControlDock::toggleRecording);
	connect(allButton, &QToolButton::clicked, this, [this] {
		setAll(std::any_of(rows.begin(), rows.end(), [](SourceRow *r) { return !r->check->isChecked(); }));
	});
	connect(settingsButton, &QToolButton::clicked, this, [this](bool on) { showSetup(on); });
	connect(soundButton, &QToolButton::clicked, this, [this] { openStudio(); });
	connect(remoteButton, &QToolButton::clicked, this, &ControlDock::openRemote);
	connect(openFolderButton, &QToolButton::clicked, this, [this] {
		QDir().mkpath(settings.folder);
		QDesktopServices::openUrl(QUrl::fromLocalFile(settings.folder));
	});
	connect(folderButton, &QPushButton::clicked, this, [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, T("Settings.Folder"), settings.folder);
		if (dir.isEmpty())
			return;
		settings.folder = dir;
		changedSetting();
	});
	connect(autoButton, &QToolButton::clicked, this, &ControlDock::toggleAuto);
	connect(talkerCountSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int n) {
		if (filling)
			return;
		resizeTalkers(n);
		changedTalk();
	});
	connect(wideBox, &QComboBox::currentIndexChanged, this, &ControlDock::changedTalk);
	connect(holdSpin, &QDoubleSpinBox::valueChanged, this, &ControlDock::changedTalk);
	connect(shotSpin, &QDoubleSpinBox::valueChanged, this, &ControlDock::changedTalk);
	auto bind = [this](QComboBox *box, QString Settings::*field) {
		connect(box, &QComboBox::currentIndexChanged, this, [this, box, field] {
			if (filling)
				return;
			settings.*field = box->currentData().toString();
			changedSetting();
		});
	};
	bind(guideBox, &Settings::guide);
	bind(encoderBox, &Settings::encoder);
	bind(qualityBox, &Settings::quality);
	connect(diskSpin, &QSpinBox::valueChanged, this, [this](int gb) {
		if (filling)
			return;
		settings.minFreeGB = gb;
		changedSetting();
	});
	connect(outputCountSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int n) {
		if (filling)
			return;
		resizeOutputs(n);
		changedSetting();
	});
}

void ControlDock::showSetup(bool on)
{
	settingsButton->setChecked(on);
	showMessage({}, false);
	mainPage->setVisible(!on);
	setupPage->setVisible(on);
	scroll->verticalScrollBar()->setValue(0);
}

void ControlDock::showSetupTab(int tab)
{
	for (int i = 0; i < tabs.size(); i++) {
		tabs[i]->setChecked(i == tab);
		tabPages[i]->setVisible(i == tab);
	}
	scroll->verticalScrollBar()->setValue(0);
}

bool ControlDock::eventFilter(QObject *o, QEvent *e)
{
	if (o == messageLabel) {
		if (e->type() == QEvent::MouseButtonRelease)
			messageLabel->hide();
		return false;
	}
	if (e->type() == QEvent::Wheel) {
		e->ignore(); /* teruskan ke area scroll */
		return true;
	}
	return QWidget::eventFilter(o, e);
}

void ControlDock::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	if (scroll)
		relayout();
}

/* Sesuaikan susunan dengan lebar dock. */
void ControlDock::relayout()
{
	const bool wide = width() >= WIDE_DOCK;
	split->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
	split->setSpacing(wide ? 16 : 9);
	const int area = (wide ? (width() - 16) / 2 : width()) - 16;
	const int count = rowOrder.size();
	int columns = std::clamp(area / SOURCE_WIDTH, 1, 4);
	if (count) {
		/* Belum muat ke bawah? Rapatkan kameranya selama namanya masih terbaca.
		 * Dihitung sendiri, karena ukuran anak belum diperbarui saat resizeEvent. */
		const int head = allButton->sizeHint().height();
		int room = height() - bar->sizeHint().height() - 12 - head;
		if (!wide && !outputRows.isEmpty())
			room -= 9 + head + outputRows.size() * (outputRows.first()->sizeHint().height() + ROW_GAP);
		const int each = rowOrder.first()->sizeHint().height() + ROW_GAP;
		auto lines = [count](int n) { return (count + n - 1) / n; };
		for (int n = columns + 1; n <= 4 && area / n >= SOURCE_TIGHT && lines(columns) * each > room; n++) {
			if (lines(n) < lines(columns))
				columns = n;
		}
	}
	if (columns != sourceColumns || rowsLayout->count() != count) {
		sourceColumns = columns;
		placeSources();
	}
	placeMessage();
	const bool small = width() < COMPACT_DOCK;
	if (small != compact) {
		compact = small;
		syncState();
	}
}

void ControlDock::placeMessage()
{
	const int w = scroll->width() - 12;
	messageLabel->setFixedWidth(std::max(60, w));
	const int tall = messageLabel->heightForWidth(messageLabel->width());
	messageLabel->resize(messageLabel->width(), tall);
	messageLabel->move(6, std::max(0, scroll->height() - tall - 5));
	messageLabel->raise();
}

void ControlDock::placeSources()
{
	for (SourceRow *row : rowOrder)
		rowsLayout->removeWidget(row);
	for (int i = 0; i < rowOrder.size(); i++)
		rowsLayout->addWidget(rowOrder[i], i / sourceColumns, i % sourceColumns);
	for (int c = 0; c < 4; c++)
		rowsLayout->setColumnStretch(c, c < sourceColumns ? 1 : 0);
}

void ControlDock::applyStyle()
{
	/* Warna netral diturunkan dari tema OBS, jadi cocok di tema gelap maupun terang. */
	const bool dark = palette().color(QPalette::Window).lightness() < 128;
	const QString ink = dark ? "255,255,255" : "0,0,0";
	const QString teal = dark ? "#34D3B4" : "#0B7F6A";
	const QString red = dark ? "#FF7B7F" : "#C62A30";
	const QString amber = dark ? "#F5B94A" : "#8F5A00";
	QString qss = R"(
#bsScroll, #bsBody { background: transparent; }
#ElQurraStudio QComboBox, #ElQurraStudio QSpinBox, #ElQurraStudio QDoubleSpinBox, #ElQurraStudio QLineEdit {
	min-height: 19px; padding: 3px 6px; margin: 0; }
#bsBar { background: rgba(INK,0.045); border: none; border-top: 1px solid rgba(INK,0.09); }
#bsTitle { font-weight: 600; background: transparent; }
#bsField, #bsSub { color: rgba(INK,0.62); background: transparent; }
#bsSub, #bsLive { font-size: 8pt; }
#bsSub[low="true"] { color: AMBER; }
#bsLive { color: TEAL; font-weight: 600; background: transparent; }
#bsFolder { background: transparent; }
#bsRow { background: rgba(INK,0.04); border: 1px solid rgba(INK,0.08); border-radius: 6px; }
#bsRow:hover { background: rgba(INK,0.08); }
#bsRow[picked="true"] { border: 1px solid TEAL; }
#bsRow[failed="true"] { border: 1px solid #D13438; }
#bsRow QCheckBox { background: transparent; spacing: 0; padding: 0; margin: 0; }
#bsRowName { background: transparent; }
#bsOutput { background: transparent; border: none; border-left: 3px solid rgba(INK,0.15); }
#bsOutput[live="true"] { border-left: 3px solid TEAL; }
#bsOutput[live="true"] #bsRowName { color: TEAL; font-weight: 600; }
#bsMark { font-size: 8pt; font-weight: 700; background: transparent; }
#bsMark[state="recording"], #bsMark[state="error"] { color: RED; }
#bsMark[state="warn"] { color: AMBER; }
#bsMessage { padding: 6px 9px; border-radius: 6px; font-size: 8pt; background: NOTE; border: 1px solid rgba(INK,0.2); }
#bsMessage[error="true"] { background: PROBLEM; border-color: #D13438; }
#bsLink { border: none; background: transparent; color: TEAL; padding: 1px 2px; }
#bsLink:hover { text-decoration: underline; }
#bsLink:disabled { color: rgba(INK,0.35); }
#bsTab { border: none; background: transparent; color: rgba(INK,0.62); padding: 3px 6px; border-radius: 6px; }
#bsTab:hover { background: rgba(INK,0.07); }
#bsTab:checked { background: rgba(INK,0.12); color: INKCOLOR; font-weight: 600; }
#bsTab[tight="true"] { font-size: 8pt; padding: 3px 1px; }
#bsAuto { border: 1px solid TEAL; color: TEAL; background: transparent; border-radius: 6px; padding: 0 5px; font-size: 8pt; }
#bsAuto:hover { background: rgba(INK,0.07); }
#bsAuto[live="true"] { color: DARKINK; background: TEAL; font-weight: 600; }
#bsAuto:focus { border-color: rgba(INK,0.75); }
#bsIcon { border: 1px solid transparent; background: rgba(INK,0.07); border-radius: 7px; padding: 5px; }
#bsIcon:hover { background: rgba(INK,0.14); }
#bsIcon:checked { border-color: TEAL; }
#bsIcon[live="true"] { background: rgba(52,211,180,0.24); }
#bsDisplayButton { border: 1px solid TEAL; color: TEAL; background: transparent;
	border-radius: 6px; padding: 2px 8px; min-height: 0; font-weight: 600; }
#bsDisplayButton:hover { background: rgba(INK,0.07); }
#bsDisplayButton[live="true"] { color: DARKINK; background: TEAL; }
#bsDisplayButton:disabled { color: rgba(INK,0.35); border-color: rgba(INK,0.15); }
#bsRecordButton { border: 2px solid transparent; color: #FFFFFF; background: #D13438;
	border-radius: 7px; padding: 4px; min-height: 0; font-weight: 700; font-size: 10pt; }
#bsRecordButton:hover { background: #B82A2F; }
#bsRecordButton[rec="true"] { color: RED; background: transparent; border-color: #D13438; }
#bsRecordButton[rec="true"]:hover { background: rgba(209,52,56,0.16); }
#bsRecordButton:disabled, #bsRecordButton[busy="true"] { color: rgba(INK,0.35); background: rgba(INK,0.08); border-color: transparent; }
#bsDisplayButton:focus, #bsRecordButton:focus, #bsIcon:focus { border-color: rgba(INK,0.75); }
)";
	qss.replace("NOTE", dark ? "#3B3F4C" : "#EEF0F4")
		.replace("PROBLEM", dark ? "#5A2A2E" : "#FBE0E0")
		.replace("DARKINK", dark ? "#06281F" : "#FFFFFF")
		.replace("INKCOLOR", dark ? "#FFFFFF" : "#000000")
		.replace("INK", ink)
		.replace("TEAL", teal)
		.replace("RED", red)
		.replace("AMBER", amber);
	setStyleSheet(fontSizes(qss));
	const QColor icon = dark ? QColor(255, 255, 255, 200) : QColor(0, 0, 0, 190);
	openFolderButton->setIcon(barIcon(Glyph::Folder, icon));
	soundButton->setIcon(barIcon(Glyph::Sliders, icon));
	remoteButton->setIcon(barIcon(Glyph::Phone, icon));
	if (studio)
		studio->applyStyle();
	if (remoteWindow)
		remoteWindow->applyStyle();
	settingsButton->setIcon(barIcon(Glyph::Gear, icon));
}

/* ---- data ---- */

void ControlDock::onSourceSignal(void *param, calldata_t *)
{
	QMetaObject::invokeMethod(static_cast<ControlDock *>(param), [param] {
		static_cast<ControlDock *>(param)->scheduleRefresh();
	}, Qt::QueuedConnection);
}

void ControlDock::onSourceRemove(void *param, calldata_t *cd)
{
	auto *dock = static_cast<ControlDock *>(param);
	auto *source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	const QString uuid = QString::fromUtf8(source ? obs_source_get_uuid(source) : "");
	QMetaObject::invokeMethod(dock, [dock, uuid] {
		dock->recorder.sourceRemoved(uuid);
		dock->scheduleRefresh();
	}, Qt::QueuedConnection);
}

void ControlDock::scheduleRefresh()
{
	if (!closed)
		refreshTimer.start();
}

void ControlDock::scheduleSave()
{
	if (!closed)
		saveTimer.start();
}

void ControlDock::refreshAll()
{
	if (closed)
		return;
	filling = true;
	refreshScenes();
	refreshScreens();
	refreshSources();
	refreshGuides();
	refreshEncoders();
	if (studio && studio->isVisible())
		studio->refresh();
	refreshTalkers();
	qualityBox->setCurrentIndex(std::max(0, qualityBox->findData(settings.quality)));
	diskSpin->setValue(settings.minFreeGB);
	outputCountSpin->setValue(outputRows.size());
	filling = false;
	syncState();
}

/* Isi kotak scene, pilih yang diminta kalau masih ada, kalau tidak pilih yang pertama. */
QString ControlDock::fillScenes(QComboBox *box, const QString &wanted)
{
	box->clear();
	struct obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		obs_source_t *s = scenes.sources.array[i];
		box->addItem(QString::fromUtf8(obs_source_get_name(s)), QString::fromUtf8(obs_source_get_uuid(s)));
	}
	obs_frontend_source_list_free(&scenes);

	const int at = box->findData(wanted);
	box->setCurrentIndex(at < 0 && box->count() ? 0 : at);
	return box->currentData().toString();
}

/* Isi kotak layar. Kalau layar yang diminta tidak ada, pakai layar tambahan pertama. */
QString ControlDock::fillScreens(QComboBox *box, const QString &wanted)
{
	box->clear();
	const auto screens = QGuiApplication::screens();
	int fallback = 0;
	bool haveExternal = false;
	for (int i = 0; i < screens.size(); i++) {
		QScreen *s = screens[i];
		const bool primary = s == QGuiApplication::primaryScreen();
		/* Tanpa nama model, Windows memberi "\\\\.\\DISPLAY1"; pakai nomor saja. */
		QString model = s->model().isEmpty() ? s->name() : s->model();
		if (model.startsWith("\\\\"))
			model = T("Display.Screen");
		const QSize px = s->size() * s->devicePixelRatio();
		box->addItem(QString("%1 %2%3 (%4×%5)")
				     .arg(model)
				     .arg(i + 1)
				     .arg(primary ? " · " + T("Display.Primary") : QString())
				     .arg(px.width())
				     .arg(px.height()),
			     HdmiRouter::screenKey(s));
		if (!primary && !haveExternal) {
			fallback = i;
			haveExternal = true;
		}
	}
	const int at = box->findData(wanted);
	box->setCurrentIndex(at < 0 ? fallback : at);
	return box->currentData().toString();
}

void ControlDock::refreshScenes()
{
	for (OutputRow *row : outputRows) {
		const QString scene = fillScenes(row->sceneBox, row->sceneUuid);
		if (scene != row->sceneUuid) {
			row->sceneUuid = scene;
			if (!row->shownOn.isEmpty()) {
				stopOutput(row);
				showMessage(T("Msg.SceneGone"), true);
			}
		}
	}
}

void ControlDock::refreshScreens()
{
	for (OutputRow *row : outputRows)
		row->screenName = fillScreens(row->screenBox, row->screenName);
}

QScreen *ControlDock::screenByName(const QString &name)
{
	for (QScreen *s : QGuiApplication::screens()) {
		if (HdmiRouter::screenKey(s) == name)
			return s;
	}
	return nullptr;
}

namespace {
struct Found {
	QString uuid, name;
	int rank;
};
}

static QString describe(obs_source_t *s)
{
	QString text = QString::fromUtf8(obs_source_get_display_name(obs_source_get_id(s)));
	const uint32_t w = obs_source_get_width(s), h = obs_source_get_height(s);
	return text + " · " + (w && h ? QString("%1×%2").arg(w).arg(h) : T("Row.NoSignal"));
}

static int sourceRank(const QString &id)
{
	for (const char *camera : {"dshow_input", "v4l2_input", "decklink-input", "aja_source", "av_capture_input",
				   "macos-avcapture", "ndi_source", "pipewire-camera-source"}) {
		if (id.startsWith(camera))
			return 0;
	}
	return id.contains("capture") ? 1 : 2;
}

void ControlDock::refreshSources()
{
	std::vector<Found> found;
	obs_enum_sources(
		[](void *param, obs_source_t *s) {
			if (obs_source_get_type(s) == OBS_SOURCE_TYPE_INPUT && !obs_source_removed(s) &&
			    (obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO))
				static_cast<std::vector<Found> *>(param)->push_back(
					{QString::fromUtf8(obs_source_get_uuid(s)),
					 QString::fromUtf8(obs_source_get_name(s)),
					 sourceRank(QString::fromUtf8(obs_source_get_unversioned_id(s)))});
			return true;
		},
		&found);
	std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
		return a.rank != b.rank ? a.rank < b.rank : a.name.localeAwareCompare(b.name) < 0;
	});

	/* "Kamera Depan" dan "Kamera Jamaah" sama-sama jadi "Kamera …" kalau dipotong biasa.
	 * Kata depan yang dipakai lebih dari satu source disingkat: "K. Depan". */
	QMap<QString, int> firstWords;
	for (const Found &f : found)
		firstWords[f.name.section(' ', 0, 0)]++;
	auto briefName = [&firstWords](const QString &name) {
		const QString first = name.section(' ', 0, 0), rest = name.section(' ', 1).trimmed();
		return first.size() < 3 || rest.isEmpty() || firstWords[first] < 2 ? QString()
										 : first.left(1) + ". " + rest;
	};

	QMap<QString, SourceRow *> old;
	old.swap(rows);
	for (SourceRow *row : rowOrder)
		rowsLayout->removeWidget(row);
	rowOrder.clear();
	for (size_t i = 0; i < found.size(); i++) {
		const Found &f = found[i];
		SourceRow *row = old.take(f.uuid);
		if (!row) {
			row = new SourceRow(f.uuid);
			connect(row, &SourceRow::toggled, this, [this, uuid = f.uuid](bool on) {
				settings.isoSources.removeAll(uuid);
				if (on)
					settings.isoSources << uuid;
				if (!filling)
					changedSetting();
			});
		}
		row->setName(f.name, briefName(f.name));
		row->check->setChecked(settings.isoSources.contains(f.uuid));
		rowOrder << row;
		rows.insert(f.uuid, row);
	}
	for (SourceRow *gone : old) {
		gone->hide();
		gone->deleteLater();
	}
	emptyLabel->setVisible(rows.isEmpty());
	allButton->setVisible(!rows.isEmpty());
	relayout();
}

void ControlDock::refreshGuides()
{
	guideBox->clear();
	for (int i = 1; i <= 6; i++)
		guideBox->addItem(T("Guide.Track").arg(i), QString("track:%1").arg(i));
	guideBox->insertSeparator(guideBox->count());
	obs_enum_sources(
		[](void *param, obs_source_t *s) {
			const uint32_t flags = obs_source_get_output_flags(s);
			if ((flags & OBS_SOURCE_AUDIO) && !(flags & OBS_SOURCE_COMPOSITE) && !obs_source_removed(s))
				static_cast<QComboBox *>(param)->addItem(QString::fromUtf8(obs_source_get_name(s)),
									 QString::fromUtf8(obs_source_get_uuid(s)));
			return true;
		},
		guideBox);
	const int at = guideBox->findData(settings.guide);
	guideBox->setCurrentIndex(std::max(0, at));
	settings.guide = guideBox->currentData().toString();
}

void ControlDock::refreshEncoders()
{
	const auto list = IsoRecorder::encoders();
	encoderBox->clear();
	encoderBox->addItem(list.empty() ? T("Encoder.Auto") : T("Encoder.Auto") + " · " + list.front().label, "auto");
	for (const auto &e : list)
		encoderBox->addItem(e.label, e.id);
	encoderBox->setCurrentIndex(std::max(0, encoderBox->findData(settings.encoder)));
}

/* ---- suara dan ganti scene otomatis ---- */

static QList<QPair<QString, QString>> audioSources()
{
	QList<QPair<QString, QString>> list; /* nama, UUID */
	obs_enum_sources(
		[](void *param, obs_source_t *s) {
			const uint32_t flags = obs_source_get_output_flags(s);
			if ((flags & OBS_SOURCE_AUDIO) && !(flags & OBS_SOURCE_COMPOSITE) && !obs_source_removed(s))
				static_cast<QList<QPair<QString, QString>> *>(param)->append(
					{QString::fromUtf8(obs_source_get_name(s)), QString::fromUtf8(obs_source_get_uuid(s))});
			return true;
		},
		&list);
	std::sort(list.begin(), list.end(),
		  [](const auto &a, const auto &b) { return a.first.localeAwareCompare(b.first) < 0; });
	return list;
}

void ControlDock::openStudio(obs_source_t *source)
{
	if (closed)
		return;
	if (!studio)
		studio = new StudioWindow(static_cast<QWidget *>(obs_frontend_get_main_window()));
	studio->openFor(source ? QString::fromUtf8(obs_source_get_uuid(source)) : QString());
}

/* ---- remot HP ---- */

void ControlDock::openRemote()
{
	if (closed)
		return;
	if (!remoteWindow)
		remoteWindow = new RemoteWindow(static_cast<QWidget *>(obs_frontend_get_main_window()), remote.server);
	remoteWindow->open();
}

void ControlDock::remoteState(QJsonObject &root) const
{
	const auto picked = std::count_if(rows.begin(), rows.end(), [](SourceRow *r) { return r->check->isChecked(); });
	root["cam"] = QJsonObject{{"on", recorder.active() && !recorder.stopping()},
				  {"busy", recorder.stopping()},
				  {"sec", recorder.elapsedMs() / 1000},
				  {"count", (int)picked}};
	QJsonArray outputs;
	for (const OutputRow *row : outputRows)
		outputs << QJsonObject{{"name", row->nameEdit->text()},
				       {"scene", row->sceneUuid},
				       {"screen", row->screenBox->currentText()},
				       {"on", !row->shownOn.isEmpty() && router.isOpen(row->shownOn)}};
	root["outs"] = outputs;
	root["auto"] = QJsonObject{{"on", autoSwitch.active()}, {"ready", AutoSwitch::ready(settings.talk).size() + !settings.talk.wideScene.isEmpty() > 1}};
	const qint64 free = IsoRecorder::freeBytes(settings.folder);
	root["disk"] = QJsonObject{{"text", free < 0 ? QString() : T("Bar.Free").arg(prettySize(free))},
				   {"low", free >= 0 && free < (qint64)settings.minFreeGB * 1024 * 1024 * 1024}};
	root["msg"] = QJsonObject{{"n", messageCount},
				  {"text", messageLabel->isHidden() ? QString() : messageLabel->text()},
				  {"bad", messageLabel->property("error").toBool()}};
}

void ControlDock::remoteDo(const QJsonObject &c)
{
	/* HP mengirim keadaan yang diinginkan, bukan "ganti", jadi pencet dua kali tidak membalikkannya. */
	const QString a = c["a"].toString();
	const bool on = c["on"].toBool();
	const int at = c["i"].toInt(-1);
	OutputRow *row = at >= 0 && at < outputRows.size() ? outputRows[at] : nullptr;
	if (closed)
		return;
	if (a == "cam") {
		if (recorder.active() != on)
			toggleRecording();
	} else if (a == "auto") {
		if (autoSwitch.active() != on)
			toggleAuto();
	} else if (a == "out" && row) {
		if (row->shownOn.isEmpty() == on)
			toggleOutput(row);
	} else if (a == "outscene" && row) {
		const int scene = row->sceneBox->findData(c["id"].toString());
		if (scene >= 0)
			row->sceneBox->setCurrentIndex(scene);
	}
}

void ControlDock::resizeTalkers(int count)
{
	while (settings.talk.talkers.size() > count)
		settings.talk.talkers.removeLast();
	while (settings.talk.talkers.size() < count)
		settings.talk.talkers << TalkerCfg();
	const bool was = filling;
	filling = true;
	refreshTalkers();
	filling = was;
}

void ControlDock::refreshTalkers()
{
	const TalkCfg &cfg = settings.talk;
	while (talkerRows.size() > cfg.talkers.size()) {
		TalkerRow *row = talkerRows.takeLast();
		talkLayout->removeWidget(row);
		row->hide();
		row->deleteLater();
	}
	while (talkerRows.size() < cfg.talkers.size()) {
		auto *row = new TalkerRow;
		talkerRows << row;
		talkLayout->addWidget(row);
		for (QComboBox *box : {row->micBox, row->sceneBox}) {
			box->installEventFilter(this);
			connect(box, &QComboBox::currentIndexChanged, this, &ControlDock::changedTalk);
		}
	}
	const auto mics = audioSources();
	/* Kotak scene dengan pilihan kosong di atas, supaya scene yang terhapus tidak diam-diam diganti. */
	auto scenes = [this](QComboBox *box, const QString &wanted, const char *none) {
		fillScenes(box, wanted);
		box->insertItem(0, T(none), QString());
		box->setCurrentIndex(std::max(0, box->findData(wanted)));
	};
	for (int i = 0; i < talkerRows.size(); i++) {
		const TalkerCfg &t = cfg.talkers[i];
		QComboBox *box = talkerRows[i]->micBox;
		box->clear();
		box->addItem(T("Talk.PickMic").arg(i + 1), QString());
		for (const auto &[name, uuid] : mics) {
			box->addItem(name, uuid + "|0");
			box->addItem(T("Talk.Left") + " · " + name, uuid + "|1");
			box->addItem(T("Talk.Right") + " · " + name, uuid + "|2");
		}
		box->setCurrentIndex(std::max(0, box->findData(t.mic + "|" + QString::number(t.side))));
		scenes(talkerRows[i]->sceneBox, t.scene, "Talk.PickScene");
	}
	scenes(wideBox, cfg.wideScene, "Talk.NoWide");
	talkerCountSpin->setValue(cfg.talkers.size());
	holdSpin->setValue(cfg.holdMs / 1000.0);
	shotSpin->setValue(cfg.minShotMs / 1000.0);
}

/* Baca ulang pilihan di tab Podcast. Kalau sedang otomatis, langsung dipakai. */
void ControlDock::changedTalk()
{
	if (filling)
		return;
	TalkCfg &cfg = settings.talk;
	const TalkCfg before = cfg;
	for (int i = 0; i < talkerRows.size() && i < cfg.talkers.size(); i++) {
		const QString mic = talkerRows[i]->micBox->currentData().toString();
		cfg.talkers[i] = TalkerCfg{mic.section('|', 0, 0), mic.section('|', 1).toInt(),
					   talkerRows[i]->sceneBox->currentData().toString()};
	}
	cfg.wideScene = wideBox->currentData().toString();
	cfg.holdMs = qRound(holdSpin->value() * 1000);
	cfg.minShotMs = qRound(shotSpin->value() * 1000);
	/* Mic yang tidak lagi dibagi kiri/kanan kembali ke mode biasa. */
	for (const TalkerCfg &t : before.talkers) {
		if (!t.side || std::any_of(cfg.talkers.begin(), cfg.talkers.end(),
					   [&t](const TalkerCfg &n) { return n.mic == t.mic && n.side; }))
			continue;
		OBSSourceAutoRelease s = obs_get_source_by_uuid(t.mic.toUtf8().constData());
		Voice::setDual(s, false);
	}
	AutoSwitch::prepare(cfg);
	if (autoSwitch.active() && !autoSwitch.start(cfg))
		autoSwitch.stop();
	changedSetting();
}

void ControlDock::toggleAuto()
{
	showMessage({}, false);
	if (autoSwitch.active())
		autoSwitch.stop();
	else if (!autoSwitch.start(settings.talk))
		showMessage(T("Talk.NotReady"), true);
}

void ControlDock::showLevels()
{
	if (closed || !isVisible())
		return;
	for (int i = 0; i < talkerRows.size() && i < settings.talk.talkers.size(); i++) {
		if (talkerRows[i]->isVisible())
			setProp(talkerRows[i], "live", AutoSwitch::level(settings.talk.talkers[i]) > -45.0f);
	}
}

/* ---- output layar ---- */

QString ControlDock::defaultOutputName(int index)
{
	switch (index) {
	case 0: return T("Output.Projector");
	case 1: return T("Output.Backup");
	case 2: return T("Output.Backup2");
	default: return T("Output.Numbered").arg(index + 1);
	}
}

QList<OutputCfg> ControlDock::rowsAsOutputs() const
{
	QList<OutputCfg> list;
	for (const OutputRow *row : outputRows)
		list << OutputCfg{row->nameEdit->text().trimmed(), row->sceneUuid, row->screenName};
	return list;
}

void ControlDock::addOutputRow()
{
	auto *row = new OutputRow;
	outputRows << row;
	outputsLayout->addWidget(row);
	setupOutputsLayout->addWidget(row->setup);
	row->sceneBox->installEventFilter(this);
	row->screenBox->installEventFilter(this);
	connect(row->toggle, &QPushButton::clicked, this, [this, row] { toggleOutput(row); });
	connect(row->nameEdit, &QLineEdit::editingFinished, this, [this, row] {
		if (row->nameEdit->text().trimmed().isEmpty())
			row->nameEdit->setText(defaultOutputName(outputRows.indexOf(row)));
		changedSetting();
	});
	connect(row->sceneBox, &QComboBox::currentIndexChanged, this, [this, row] {
		if (filling)
			return;
		row->sceneUuid = row->sceneBox->currentData().toString();
		if (!row->shownOn.isEmpty())
			router.setScene(row->shownOn, row->sceneUuid);
		changedSetting();
	});
	connect(row->screenBox, &QComboBox::currentIndexChanged, this, [this, row] {
		if (filling)
			return;
		moveOutput(row);
	});
}

/* Isi ulang semua baris dari daftar pengaturan. Baris yang hilang dihentikan dulu. */
void ControlDock::applyOutputs(const QList<OutputCfg> &cfg)
{
	while (outputRows.size() > cfg.size()) {
		OutputRow *row = outputRows.takeLast();
		if (!row->shownOn.isEmpty())
			router.close(row->shownOn);
		row->shownOn.clear();
		outputsLayout->removeWidget(row);
		setupOutputsLayout->removeWidget(row->setup);
		row->setup->hide();
		row->setup->deleteLater();
		row->hide();
		row->deleteLater();
	}
	while (outputRows.size() < cfg.size())
		addOutputRow();
	for (int i = 0; i < cfg.size(); i++) {
		OutputRow *row = outputRows[i];
		row->nameEdit->setText(cfg[i].name.isEmpty() ? defaultOutputName(i) : cfg[i].name);
		row->sceneUuid = cfg[i].scene;
		row->screenName = cfg[i].screen;
	}
}

void ControlDock::resizeOutputs(int count)
{
	QList<OutputCfg> cfg = rowsAsOutputs();
	while (cfg.size() < count)
		cfg << OutputCfg{QString(), QString(), QString()};
	while (cfg.size() > count)
		cfg.removeLast();
	applyOutputs(cfg);
	scheduleRefresh();
}

bool ControlDock::screenBusy(const QString &name, const OutputRow *except) const
{
	for (const OutputRow *row : outputRows) {
		if (row != except && row->shownOn == name)
			return true;
	}
	return false;
}

bool ControlDock::startOutput(OutputRow *row)
{
	QScreen *screen = screenByName(row->screenName);
	if (!screen || row->sceneUuid.isEmpty()) {
		showMessage(T("Msg.DisplayFailed"), true);
		return false;
	}
	if (screenBusy(row->screenName, row)) {
		showMessage(T("Msg.ScreenBusy"), true);
		return false;
	}
	if (!router.open(screen, row->sceneUuid)) {
		showMessage(T("Msg.DisplayFailed"), true);
		return false;
	}
	row->shownOn = row->screenName;
	if (screen == window()->screen())
		showMessage(T("Msg.EscToClose"), false);
	return true;
}

void ControlDock::stopOutput(OutputRow *row)
{
	if (!row->shownOn.isEmpty())
		router.close(row->shownOn);
	row->shownOn.clear();
}

void ControlDock::stopAllOutputs()
{
	router.closeAll();
	for (OutputRow *row : outputRows)
		row->shownOn.clear();
}

void ControlDock::toggleOutput(OutputRow *row)
{
	showMessage({}, false);
	if (row->shownOn.isEmpty())
		startOutput(row);
	else
		stopOutput(row);
	syncState();
}

/* Layar diganti: kalau sedang tayang, pindahkan ke layar baru. */
void ControlDock::moveOutput(OutputRow *row)
{
	const bool was = !row->shownOn.isEmpty();
	stopOutput(row);
	row->screenName = row->screenBox->currentData().toString();
	if (was)
		startOutput(row);
	changedSetting();
}

/* ---- rekaman ---- */

void ControlDock::changedSetting()
{
	settings.outputs = rowsAsOutputs();
	syncState();
	obs_frontend_save();
}

void ControlDock::toggleRecording()
{
	/* Kunci sebentar setelah mulai, supaya klik dua kali tidak langsung menghentikan rekaman. */
	if (recorder.active() && (recorder.stopping() || recorder.elapsedMs() < STOP_LOCK_MS))
		return;
	showMessage({}, false);
	if (recorder.active()) {
		blog(LOG_INFO, "[el-qurra-studio] Stop All pressed");
		recorder.stop();
		return;
	}
	Settings run = settings;
	run.isoSources.clear();
	for (SourceRow *row : rowOrder) {
		if (row->check->isChecked())
			run.isoSources << row->uuid;
	}
	QString error;
	recorder.start(run, error);
	if (!error.isEmpty())
		showMessage(error, true);
}

void ControlDock::setAll(bool on)
{
	filling = true;
	for (SourceRow *row : rows)
		row->check->setChecked(on);
	filling = false;
	changedSetting();
}

void ControlDock::showMessage(const QString &text, bool isError)
{
	messageLabel->setText(text);
	messageCount += !text.isEmpty();
	setProp(messageLabel, "error", isError);
	messageLabel->setVisible(!text.isEmpty());
	placeMessage();
	/* Kabar baik hilang sendiri; masalah tetap terlihat sampai ada tindakan berikutnya. */
	if (!isError && !text.isEmpty())
		QTimer::singleShot(5000, this, [this, text] {
			if (messageLabel->text() == text)
				messageLabel->hide();
		});
}

/* ---- tampilan ---- */

void ControlDock::syncState()
{
	if (closed)
		return;

	int liveCount = 0;
	/* Output yang jendelanya sudah tertutup (Esc, layar dicabut) dianggap mati. */
	for (OutputRow *row : outputRows) {
		if (!row->shownOn.isEmpty() && !router.isOpen(row->shownOn))
			row->shownOn.clear();
		const bool live = !row->shownOn.isEmpty();
		liveCount += live;
		row->nameLabel->setText(row->nameEdit->text());
		row->setToolTip(row->nameEdit->text() + "\n" + row->screenBox->currentText());
		row->toggle->setText(compact ? (live ? "■" : "▶") : live ? T("Display.Stop") : T("Display.Start"));
		row->toggle->setToolTip(live ? T("Display.Stop") : T("Display.Start"));
		row->toggle->setAccessibleName(row->toggle->toolTip() + " " + row->nameEdit->text());
		/* Lebar tombol tetap sama saat tulisannya berganti, jadi baris tidak bergeser. */
		const QFontMetrics fm(row->toggle->font());
		row->toggle->setFixedWidth(compact ? 30
						   : std::max(fm.horizontalAdvance(T("Display.Start")),
							      fm.horizontalAdvance(T("Display.Stop"))) + 24);
		setProp(row, "live", live);
		row->toggle->setEnabled(live || (row->sceneBox->count() && row->screenBox->count()));
		setProp(row->toggle, "live", live);
	}

	const bool haveMic = std::any_of(settings.talk.talkers.begin(), settings.talk.talkers.end(),
					 [](const TalkerCfg &t) { return !t.mic.isEmpty(); });
	const bool autoOn = autoSwitch.active();
	autoButton->setVisible(haveMic);
	autoButton->setText(autoOn ? "■ " + T("Talk.On") : "▶ " + (compact ? T("Talk.OffShort") : T("Talk.Off")));
	autoButton->setAccessibleName(autoOn ? T("Talk.On") : T("Talk.Off"));
	setProp(autoButton, "live", autoOn);

	liveLabel->setText(liveCount ? "● " + (compact ? QString::number(liveCount) : T("Output.LiveCount").arg(liveCount))
				     : QString());
	for (QToolButton *t : tabs)
		setProp(t, "tight", compact);

	const bool rec = recorder.active();
	const int picked = (int)std::count_if(rows.begin(), rows.end(),
					      [](SourceRow *r) { return r->check->isChecked(); });

	allButton->setText(picked == rows.size() ? T("Iso.None") : T("Iso.All"));
	allButton->setEnabled(!rec);

	recordButton->setText(recordText());
	/* Selama merekam atau menyimpan tombol tidak dimatikan: kalau dimatikan, fokus keyboard
	 * lompat ke tombol sebelah. Klik yang tidak berlaku diabaikan di toggleRecording. */
	recordButton->setEnabled(rec || picked);
	setProp(recordButton, "rec", rec && !recorder.stopping());
	setProp(recordButton, "busy", recorder.stopping());

	for (QWidget *w : std::initializer_list<QWidget *>{guideBox, encoderBox, qualityBox, folderButton, diskSpin})
		w->setEnabled(!rec);
	outputCountSpin->setEnabled(!rec);
	folderLabel->setText(QDir::toNativeSeparators(settings.folder));
	folderLabel->setToolTip(folderLabel->text());
	tick();
}

QString ControlDock::recordText() const
{
	if (recorder.stopping())
		return T("Bar.Saving");
	if (recorder.active()) {
		const qint64 sec = recorder.elapsedMs() / 1000;
		return QString("%1 · %2:%3:%4")
			.arg(T("Bar.Stop"))
			.arg(sec / 3600, 2, 10, QChar('0'))
			.arg(sec / 60 % 60, 2, 10, QChar('0'))
			.arg(sec % 60, 2, 10, QChar('0'));
	}
	const auto picked = std::count_if(rows.begin(), rows.end(), [](SourceRow *r) { return r->check->isChecked(); });
	return picked ? T("Bar.Record").arg(picked) : T("Bar.PickFirst");
}

/* Beri tahu kalau PC kewalahan: >10% frame hilang selama 3 detik berturut-turut. */
void ControlDock::watchLoad()
{
	const uint32_t total = obs_get_total_frames(), lagged = obs_get_lagged_frames();
	const uint32_t frames = total - lastTotal, lost = lagged - lastLagged;
	lastTotal = total;
	lastLagged = lagged;
	if (!recorder.active() || recorder.stopping()) {
		slowSeconds = 0;
		return;
	}
	slowSeconds = frames && lost * 10 > frames ? slowSeconds + 1 : 0;
	if (slowSeconds == 3)
		showMessage(T("Msg.Overload"), true);
}

void ControlDock::tick()
{
	if (closed || !isVisible())
		return;
	const bool rec = recorder.active();
	quint64 written = 0;
	for (SourceRow *row : rows) {
		OBSSourceAutoRelease s = obs_get_source_by_uuid(row->uuid.toUtf8().constData());
		const IsoInfo info = recorder.info(row->uuid);
		written += info.bytes;
		row->setLocked(rec);
		row->setInfo(info, s ? describe(s) : QString(),
			     s && obs_source_get_width(s) && obs_source_get_height(s));
	}
	recordButton->setText(recordText());
	const qint64 free = IsoRecorder::freeBytes(settings.folder);
	QString disk = free < 0 ? QString() : compact ? prettySize(free) : T("Bar.Free").arg(prettySize(free));
	if (rec)
		disk = prettySize((qint64)written) + (disk.isEmpty() ? QString() : " · " + disk);
	diskLabel->setText(disk);
	diskLabel->setToolTip(QDir::toNativeSeparators(settings.folder));
	/* Peringatkan sebelum tombol rekam ditekan, bukan sesudah ditolak. */
	setProp(diskLabel, "low", free >= 0 && free < (qint64)settings.minFreeGB * 1024 * 1024 * 1024);
}

/* ---- OBS ---- */

void ControlDock::showOnStart()
{
	/* Setiap OBS dibuka, pastikan dock terlihat. Kalau sudah tampil, tidak diapa-apakan. */
	auto *frame = qobject_cast<QDockWidget *>(parentWidget());
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!frame || !main || frame->isVisible())
		return;
	main->addDockWidget(Qt::RightDockWidgetArea, frame);
	frame->setFloating(false);
	frame->show();
	main->resizeDocks({frame}, {340}, Qt::Horizontal);
}

void ControlDock::frontendEvent(enum obs_frontend_event event)
{
	remote.server.poke();
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		recorder.stopSync();
		recorder.clearErrors();
		autoSwitch.stop();
		stopAllOutputs();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		remote.server.load();
		showOnStart();
		scheduleRefresh();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		autoSwitch.sceneChanged();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		scheduleRefresh();
		break;
	case OBS_FRONTEND_EVENT_THEME_CHANGED:
		setStyleSheet({});
		applyStyle();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		shutdown();
		break;
	default:
		break;
	}
}

void ControlDock::saveLoad(obs_data_t *data, bool saving)
{
	if (saving) {
		settings.outputs = rowsAsOutputs();
		settings.save(data);
		return;
	}
	stopAllOutputs();
	settings.load(data);
	applyOutputs(settings.outputs);
	scheduleRefresh();
}
