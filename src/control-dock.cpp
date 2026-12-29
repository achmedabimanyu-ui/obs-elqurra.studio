#include "control-dock.hpp"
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
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QUrl>
#include <algorithm>
#include <vector>

static constexpr int STOP_LOCK_MS = 1500;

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

static QFrame *card(QVBoxLayout *&layout)
{
	auto *frame = new QFrame;
	frame->setObjectName("bsCard");
	layout = new QVBoxLayout(frame);
	layout->setContentsMargins(12, 9, 12, 10);
	layout->setSpacing(8);
	return frame;
}

static QComboBox *combo(const char *accessible)
{
	auto *box = new QComboBox;
	box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	box->setMinimumContentsLength(6);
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
	p.drawText(contentsRect(), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
		   fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
}

/* ---- SourceRow ---- */

SourceRow::SourceRow(const QString &uuid_, QWidget *parent) : QFrame(parent), uuid(uuid_)
{
	setObjectName("bsRow");
	setCursor(Qt::PointingHandCursor);
	check = new QCheckBox(this);
	check->setAttribute(Qt::WA_TransparentForMouseEvents);
	name = new ElideLabel(this);
	name->setObjectName("bsRowName");
	sub = new ElideLabel(this);
	sub->setObjectName("bsSub");
	pill = new QLabel(this);
	pill->setObjectName("bsPill");
	pill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	auto *text = new QVBoxLayout;
	text->setSpacing(1);
	text->addWidget(name);
	text->addWidget(sub);
	auto *row = new QHBoxLayout(this);
	row->setContentsMargins(10, 5, 10, 5);
	row->setSpacing(8);
	row->addWidget(check);
	row->addLayout(text, 1);
	row->addWidget(pill);
	connect(check, &QCheckBox::toggled, this, [this](bool on) {
		setProp(this, "picked", on);
		emit toggled(on);
	});
}

void SourceRow::setSource(const QString &title, const QString &detail)
{
	name->setText(title);
	check->setAccessibleName(title);
	sub->setText(detail);
	setToolTip(title);
}

void SourceRow::setInfo(const IsoInfo &info, const QString &detail)
{
	static const char *keys[] = {"Status.Standby", "Status.Recording", "Status.Saving", "Status.Error"};
	static const char *states[] = {"standby", "recording", "saving", "error"};
	const int i = (int)info.status;
	pill->setText(T(keys[i]));
	setProp(pill, "state", states[i]);
	pill->setVisible(check->isChecked() || info.status != IsoStatus::Standby);

	QString line = detail;
	if (info.status == IsoStatus::Error) {
		line = info.error;
	} else if (info.status != IsoStatus::Standby) {
		line = prettySize((qint64)info.bytes);
		if (info.fellBack)
			line += " · " + T("Row.Fallback");
		if (info.skippedFrames)
			line += " · " + T("Row.Skipped").arg(info.skippedFrames);
	}
	sub->setText(line);
	setToolTip(info.status == IsoStatus::Error ? name->text() + "\n" + info.error : name->text());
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

/* Satu output layar: nama, scene, layar, tombol tayang. Jumlahnya diatur di Pengaturan. */
class OutputRow : public QFrame {
public:
	OutputRow()
	{
		setObjectName("bsRow");
		nameEdit = new QLineEdit;
		nameEdit->setObjectName("bsName");
		nameEdit->setMaxLength(40);
		nameEdit->setToolTip(T("Output.Rename"));
		nameEdit->setAccessibleName(T("Output.Name"));
		toggle = new QPushButton;
		toggle->setObjectName("bsDisplayButton");
		toggle->setCursor(Qt::PointingHandCursor);
		sceneBox = combo("Display.Scene");
		screenBox = combo("Display.Screen");

		auto *head = new QHBoxLayout;
		head->addWidget(nameEdit, 1);
		head->addWidget(toggle);

		auto *grid = new QGridLayout;
		grid->setHorizontalSpacing(8);
		grid->setVerticalSpacing(6);
		grid->addWidget(label(T("Display.Scene"), "bsField"), 0, 0);
		grid->addWidget(sceneBox, 0, 1);
		grid->addWidget(label(T("Display.Screen"), "bsField"), 1, 0);
		grid->addWidget(screenBox, 1, 1);

		auto *col = new QVBoxLayout(this);
		col->setContentsMargins(10, 8, 10, 8);
		col->setSpacing(6);
		col->addLayout(head);
		col->addLayout(grid);
	}

	QString sceneUuid;  /* scene yang dipilih */
	QString screenName; /* layar yang dipilih */
	QString shownOn;    /* layar tempat output ini sedang tayang, kosong kalau mati */
	QLineEdit *nameEdit;
	QComboBox *sceneBox, *screenBox;
	QPushButton *toggle;
};

/* ---- ControlDock ---- */

ControlDock::ControlDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("ElQurraStudio");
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
	connect(&router, &HdmiRouter::changed, this, &ControlDock::syncState);
	connect(&router, &HdmiRouter::screenLost, this, [this] { showMessage(T("Msg.ScreenLost"), true); });
	connect(qGuiApp, &QGuiApplication::screenAdded, this, &ControlDock::scheduleRefresh);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, &ControlDock::scheduleRefresh);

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
	if (closed)
		return;
	closed = true;
	ticker.stop();
	refreshTimer.stop();
	saveTimer.stop();
	signal_handler_t *sh = obs_get_signal_handler();
	signal_handler_disconnect(sh, "source_create", onSourceSignal, this);
	signal_handler_disconnect(sh, "source_rename", onSourceSignal, this);
	signal_handler_disconnect(sh, "source_remove", onSourceRemove, this);
	recorder.stopSync();
	router.shutdown();
	for (OutputRow *row : outputRows)
		row->shownOn.clear();
}

void ControlDock::buildUi()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	auto *scroll = new QScrollArea;
	scroll->setObjectName("bsScroll");
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *body = new QWidget;
	body->setObjectName("bsBody");
	auto *column = new QVBoxLayout(body);
	column->setContentsMargins(8, 8, 8, 8);
	column->setSpacing(8);
	scroll->setWidget(body);
	outer->addWidget(scroll, 1);

	QVBoxLayout *l;

	/* Daftar source */
	column->addWidget(card(l));
	auto *head = new QHBoxLayout;
	head->addWidget(label(T("Iso.Title"), "bsTitle"));
	countLabel = label("", "bsSub");
	head->addWidget(countLabel, 1);
	allButton = new QToolButton;
	allButton->setObjectName("bsLink");
	allButton->setCursor(Qt::PointingHandCursor);
	head->addWidget(allButton);
	l->addLayout(head);
	emptyLabel = label(T("Iso.Empty"), "bsSub");
	emptyLabel->setWordWrap(true);
	l->addWidget(emptyLabel);
	rowsLayout = new QVBoxLayout;
	rowsLayout->setSpacing(6);
	l->addLayout(rowsLayout);

	/* Output layar */
	column->addWidget(card(l));
	head = new QHBoxLayout;
	head->addWidget(label(T("Output.Title"), "bsTitle"));
	head->addStretch(1);
	l->addLayout(head);
	outputsLayout = new QVBoxLayout;
	outputsLayout->setSpacing(6);
	l->addLayout(outputsLayout);

	/* Pengaturan rekaman dan output */
	column->addWidget(card(l));
	settingsButton = new QToolButton;
	settingsButton->setObjectName("bsFold");
	settingsButton->setText(T("Settings.Title"));
	settingsButton->setCheckable(true);
	settingsButton->setArrowType(Qt::RightArrow);
	settingsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	settingsButton->setCursor(Qt::PointingHandCursor);
	l->addWidget(settingsButton);
	settingsPanel = new QWidget;
	auto *form = new QFormLayout(settingsPanel);
	form->setContentsMargins(0, 0, 0, 0);
	form->setHorizontalSpacing(10);
	form->setVerticalSpacing(7);
	outputCountSpin = new QSpinBox;
	outputCountSpin->setRange(Settings::OUTPUT_MIN, Settings::OUTPUT_MAX);
	outputCountSpin->setAccessibleName(T("Output.Count"));
	outputCountSpin->setToolTip(T("Output.CountTip"));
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
	folderRow->addWidget(folderLabel, 1);
	folderRow->addWidget(folderButton);
	form->addRow(label(T("Output.Count"), "bsField"), outputCountSpin);
	form->addRow(label(T("Settings.Guide"), "bsField"), guideBox);
	form->addRow(label(T("Settings.Folder"), "bsField"), folderRow);
	form->addRow(label(T("Settings.Encoder"), "bsField"), encoderBox);
	form->addRow(label(T("Settings.Quality"), "bsField"), qualityBox);
	form->addRow(label(T("Settings.MinDisk"), "bsField"), diskSpin);
	settingsPanel->hide();
	l->addWidget(settingsPanel);

	column->addStretch(1);

	/* Bilah bawah: selalu terlihat */
	auto *bar = new QFrame;
	bar->setObjectName("bsBar");
	auto *barLayout = new QVBoxLayout(bar);
	barLayout->setContentsMargins(10, 8, 10, 6);
	barLayout->setSpacing(5);
	messageLabel = label("", "bsMessage");
	messageLabel->setWordWrap(true);
	messageLabel->hide();
	barLayout->addWidget(messageLabel);
	recordButton = new QPushButton;
	recordButton->setObjectName("bsRecordButton");
	recordButton->setCursor(Qt::PointingHandCursor);
	barLayout->addWidget(recordButton);
	auto *foot = new QHBoxLayout;
	timeLabel = label("", "bsTime");
	diskLabel = label("", "bsSub");
	openFolderButton = new QToolButton;
	openFolderButton->setObjectName("bsLink");
	openFolderButton->setText(T("Bar.OpenFolder"));
	openFolderButton->setCursor(Qt::PointingHandCursor);
	foot->addWidget(timeLabel);
	foot->addWidget(diskLabel, 1);
	foot->addWidget(openFolderButton);
	barLayout->addLayout(foot);
	outer->addWidget(bar);

	/* Interaksi */
	connect(recordButton, &QPushButton::clicked, this, &ControlDock::toggleRecording);
	connect(allButton, &QToolButton::clicked, this, [this] {
		setAll(std::any_of(rows.begin(), rows.end(), [](SourceRow *r) { return !r->check->isChecked(); }));
	});
	connect(settingsButton, &QToolButton::toggled, this, [this, scroll](bool on) {
		settingsPanel->setVisible(on);
		settingsButton->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
		if (on)
			QTimer::singleShot(0, this, [this, scroll] {
				scroll->verticalScrollBar()->setValue(settingsButton->mapTo(scroll->widget(), QPoint()).y() - 8);
			});
	});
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
#bsCard { background: rgba(INK,0.045); border: 1px solid rgba(INK,0.09); border-radius: 10px; }
#bsBar { background: rgba(INK,0.045); border: none; border-top: 1px solid rgba(INK,0.09); }
#bsTitle { font-weight: 600; background: transparent; }
#bsName { font-weight: 600; background: transparent; border: none; border-bottom: 1px solid transparent;
	padding: 2px 0; color: INKCOLOR; }
#bsName:hover { border-bottom: 1px solid rgba(INK,0.25); }
#bsName:focus { border-bottom: 1px solid TEAL; }
#bsField, #bsSub { color: rgba(INK,0.62); background: transparent; }
#bsSub { font-size: 8pt; }
#bsFolder { background: transparent; }
#bsTime { font-weight: 600; color: RED; background: transparent; }
#bsRow { background: rgba(INK,0.035); border: 1px solid rgba(INK,0.07); border-radius: 8px; }
#bsRow:hover { background: rgba(INK,0.075); }
#bsRow[picked="true"] { border: 1px solid TEAL; }
#bsRow QCheckBox { background: transparent; }
#bsRowName { background: transparent; }
#bsPill { font-size: 8pt; font-weight: 600; padding: 2px 8px; border-radius: 8px;
	color: rgba(INK,0.7); background: rgba(INK,0.1); }
#bsPill[state="recording"] { color: #FFFFFF; background: #D13438; }
#bsPill[state="saving"] { color: AMBER; background: rgba(INK,0.1); }
#bsPill[state="error"] { color: RED; background: rgba(209,52,56,0.18); }
#bsPill[state="live"] { color: TEAL; background: rgba(INK,0.1); }
#bsMessage { padding: 7px 10px; border-radius: 8px; background: rgba(INK,0.07); }
#bsMessage[error="true"] { color: RED; background: rgba(209,52,56,0.16); }
#bsLink { border: none; background: transparent; color: TEAL; padding: 2px 4px; }
#bsLink:hover { text-decoration: underline; }
#bsLink:disabled { color: rgba(INK,0.35); }
#bsFold { border: none; background: transparent; font-weight: 600; padding: 0; }
#bsDisplayButton { border: 1px solid TEAL; color: TEAL; background: transparent;
	border-radius: 7px; padding: 4px 12px; font-weight: 600; }
#bsDisplayButton:hover { background: rgba(INK,0.07); }
#bsDisplayButton[live="true"] { color: DARKINK; background: TEAL; }
#bsDisplayButton:disabled { color: rgba(INK,0.35); border-color: rgba(INK,0.15); }
#bsRecordButton { border: 2px solid transparent; color: #FFFFFF; background: #D13438;
	border-radius: 9px; padding: 7px; font-weight: 700; font-size: 11pt; }
#bsRecordButton:hover { background: #B82A2F; }
#bsRecordButton[rec="true"] { color: RED; background: transparent; border-color: #D13438; }
#bsRecordButton[rec="true"]:hover { background: rgba(209,52,56,0.16); }
#bsRecordButton:disabled { color: rgba(INK,0.35); background: rgba(INK,0.08); border-color: transparent; }
#bsDisplayButton:focus, #bsRecordButton:focus { border-color: rgba(INK,0.75); }
)";
	qss.replace("DARKINK", dark ? "#06281F" : "#FFFFFF")
		.replace("INKCOLOR", dark ? "#FFFFFF" : "#000000")
		.replace("INK", ink)
		.replace("TEAL", teal)
		.replace("RED", red)
		.replace("AMBER", amber);
	setStyleSheet(qss);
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
		box->addItem(QString("%1 %2 (%3×%4)%5")
				     .arg(model)
				     .arg(i + 1)
				     .arg(px.width())
				     .arg(px.height())
				     .arg(primary ? " · " + T("Display.Primary") : QString()),
			     s->name());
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
		if (s->name() == name)
			return s;
	}
	return nullptr;
}

namespace {
struct Found {
	QString uuid, name, detail;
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
					 QString::fromUtf8(obs_source_get_name(s)), describe(s),
					 sourceRank(QString::fromUtf8(obs_source_get_unversioned_id(s)))});
			return true;
		},
		&found);
	std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) {
		return a.rank != b.rank ? a.rank < b.rank : a.name.localeAwareCompare(b.name) < 0;
	});

	QMap<QString, SourceRow *> old;
	old.swap(rows);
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
		row->setSource(f.name, f.detail);
		row->check->setChecked(settings.isoSources.contains(f.uuid));
		rowsLayout->removeWidget(row);
		rowsLayout->insertWidget((int)i, row);
		rows.insert(f.uuid, row);
	}
	for (SourceRow *gone : old) {
		gone->hide();
		gone->deleteLater();
	}
	emptyLabel->setVisible(rows.isEmpty());
	allButton->setVisible(!rows.isEmpty());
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
	showMessage({}, false);
	if (recorder.active()) {
		blog(LOG_INFO, "[el-qurra-studio] Stop All pressed");
		recorder.stop();
		return;
	}
	Settings run = settings;
	run.isoSources.clear();
	for (int i = 0; i < rowsLayout->count(); i++) {
		auto *row = qobject_cast<SourceRow *>(rowsLayout->itemAt(i)->widget());
		if (row && row->check->isChecked())
			run.isoSources << row->uuid;
	}
	QString error;
	const bool started = recorder.start(run, error);
	if (!error.isEmpty())
		showMessage(error, true);
	if (started)
		QTimer::singleShot(STOP_LOCK_MS + 50, this, &ControlDock::syncState);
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
	setProp(messageLabel, "error", isError);
	messageLabel->setVisible(!text.isEmpty());
	/* Kabar baik hilang sendiri; masalah tetap terlihat sampai ada tindakan berikutnya. */
	if (!isError && !text.isEmpty())
		QTimer::singleShot(8000, this, [this, text] {
			if (messageLabel->text() == text)
				messageLabel->hide();
		});
}

/* ---- tampilan ---- */

void ControlDock::syncState()
{
	if (closed)
		return;

	/* Output yang jendelanya sudah tertutup (Esc, layar dicabut) dianggap mati. */
	for (OutputRow *row : outputRows) {
		if (!row->shownOn.isEmpty() && !router.isOpen(row->shownOn))
			row->shownOn.clear();
		const bool live = !row->shownOn.isEmpty();
		row->toggle->setText(live ? T("Display.Stop") : T("Display.Start"));
		row->toggle->setEnabled(live || (row->sceneBox->count() && row->screenBox->count()));
		setProp(row->toggle, "live", live);
	}

	const bool rec = recorder.active();
	const int picked = (int)std::count_if(rows.begin(), rows.end(),
					      [](SourceRow *r) { return r->check->isChecked(); });

	countLabel->setText(picked ? T("Iso.Picked").arg(picked) : QString());
	allButton->setText(picked == rows.size() ? T("Iso.None") : T("Iso.All"));
	allButton->setEnabled(!rec);

	recordButton->setText(recorder.stopping() ? T("Bar.Saving")
			      : rec               ? T("Bar.Stop")
			      : picked            ? T("Bar.Record").arg(picked)
						  : T("Bar.PickFirst"));
	/* Kunci sebentar setelah mulai, supaya klik dua kali tidak langsung menghentikan rekaman. */
	const bool justStarted = rec && recorder.elapsedMs() < STOP_LOCK_MS;
	recordButton->setEnabled(!recorder.stopping() && !justStarted && (rec || picked));
	setProp(recordButton, "rec", rec);

	for (QWidget *w : std::initializer_list<QWidget *>{guideBox, encoderBox, qualityBox, folderButton, diskSpin})
		w->setEnabled(!rec);
	outputCountSpin->setEnabled(!rec);
	folderLabel->setText(QDir::toNativeSeparators(settings.folder));
	folderLabel->setToolTip(folderLabel->text());
	tick();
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
	for (SourceRow *row : rows) {
		OBSSourceAutoRelease s = obs_get_source_by_uuid(row->uuid.toUtf8().constData());
		row->setLocked(rec);
		row->setInfo(recorder.info(row->uuid), s ? describe(s) : QString());
	}
	const qint64 sec = recorder.elapsedMs() / 1000;
	timeLabel->setVisible(rec);
	timeLabel->setText(QString("%1:%2:%3")
				   .arg(sec / 3600, 2, 10, QChar('0'))
				   .arg(sec / 60 % 60, 2, 10, QChar('0'))
				   .arg(sec % 60, 2, 10, QChar('0')));
	const qint64 free = IsoRecorder::freeBytes(settings.folder);
	diskLabel->setText(free < 0 ? QString() : T("Bar.Free").arg(prettySize(free)));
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
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		recorder.stopSync();
		recorder.clearErrors();
		stopAllOutputs();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		showOnStart();
		scheduleRefresh();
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
