#include "studio-window.hpp"
#include "preset-store.hpp"
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/config-file.h>
#include <QEvent>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>

static constexpr int CARD_WIDTH = 140;

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

static const VoiceParam &param(const QString &key)
{
	for (const VoiceParam &p : voiceParams())
		if (key == p.key)
			return p;
	return voiceParams().front();
}

static void setProp(QWidget *w, const char *name, const QVariant &value)
{
	if (w->property(name) == value)
		return;
	w->setProperty(name, value);
	w->style()->unpolish(w);
	w->style()->polish(w);
}

/* Bertanya dengan tombol berisi kata kerjanya, bukan Yes/No. */
static bool confirm(QWidget *parent, const char *action, const QString &question)
{
	QMessageBox box(QMessageBox::Question, T(action), question, QMessageBox::NoButton, parent);
	QPushButton *yes = box.addButton(T(action), QMessageBox::AcceptRole);
	box.setDefaultButton(box.addButton(T("Studio.Cancel"), QMessageBox::RejectRole));
	box.exec();
	return box.clickedButton() == yes;
}

static QComboBox *combo(const char *accessible, int width)
{
	auto *box = new QComboBox;
	box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	box->setMinimumContentsLength(4);
	box->setMinimumWidth(width);
	box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	box->setAccessibleName(T(accessible));
	return box;
}

StudioWindow::StudioWindow(QWidget *parent) : QDialog(parent)
{
	setObjectName("ElQurraSound");
	setWindowTitle("El Qurra Studio · " + T("Studio.Title"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	buildUi();
	applyStyle();
	resize(CARD_WIDTH * 6 + 76, 462);
	setMinimumSize(570, 320);
	ticker.setInterval(50);
	connect(&ticker, &QTimer::timeout, this, &StudioWindow::tick);
	saveTimer.setSingleShot(true);
	saveTimer.setInterval(800);
	connect(&saveTimer, &QTimer::timeout, this, [] { obs_frontend_save(); });
}

OBSSourceAutoRelease StudioWindow::source() const
{
	return mic.isEmpty() ? OBSSourceAutoRelease() : OBSSourceAutoRelease(obs_get_source_by_uuid(mic.toUtf8().constData()));
}

/* ---- susunan ---- */

QWidget *StudioWindow::header()
{
	auto *top = new QFrame;
	top->setObjectName("ssHeader");
	auto *rows = new QVBoxLayout(top);
	rows->setContentsMargins(12, 10, 12, 10);
	rows->setSpacing(8);

	auto button = [](const char *key, const char *tip) {
		auto *b = new QPushButton(T(key));
		b->setObjectName("ssButton");
		b->setToolTip(T(tip));
		b->setCursor(Qt::PointingHandCursor);
		b->setAutoDefault(false);
		b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		return b;
	};
	auto text = [](const char *key) {
		auto *l = new QLabel(T(key));
		l->setObjectName("ssField");
		return l;
	};

	/* Baris 1: suara siapa, dan preset apa */
	auto *line = new QHBoxLayout;
	line->setSpacing(8);
	micBox = combo("Studio.Mic", 90);
	presetBox = combo("Voice.Preset", 90);
	saveButton = button("Studio.Save", "Studio.SaveTip");
	resetButton = button("Studio.Reset", "Studio.ResetTip");
	deleteButton = button("Studio.Delete", "Studio.DeleteTip");
	line->addWidget(text("Studio.Mic"));
	line->addWidget(micBox, 2);
	line->addSpacing(6);
	line->addWidget(text("Studio.Preset"));
	line->addWidget(presetBox, 3);
	line->addWidget(resetButton);
	line->addWidget(saveButton);
	line->addWidget(deleteButton);
	rows->addLayout(line);

	/* Baris 2: dengar dan lihat hasilnya */
	line = new QHBoxLayout;
	line->setSpacing(8);
	monitorButton = button("Studio.Monitor", "Studio.MonitorTip");
	monitorButton->setCheckable(true);
	deviceBox = combo("Studio.Device", 90);
	deviceBox->setToolTip(T("Studio.Device"));
	compareButton = button("Studio.Compare", "Studio.CompareTip");
	compareButton->setCheckable(true);
	inBar = new LevelBar;
	outBar = new LevelBar;
	auto *bars = new QGridLayout;
	bars->setHorizontalSpacing(6);
	bars->setVerticalSpacing(1);
	bars->addWidget(text("Studio.In"), 0, 0);
	bars->addWidget(inBar, 0, 1);
	bars->addWidget(text("Studio.OutLevel"), 1, 0);
	bars->addWidget(outBar, 1, 1);
	line->addWidget(monitorButton);
	line->addWidget(deviceBox, 2);
	line->addWidget(compareButton);
	line->addSpacing(6);
	line->addLayout(bars, 3);
	rows->addLayout(line);

	statusLabel = new QLabel;
	statusLabel->setObjectName("ssStatus");
	statusLabel->setWordWrap(true);
	statusLabel->hide();
	rows->addWidget(statusLabel);
	return top;
}

QWidget *StudioWindow::dial(const char *key, const QColor &color, int diameter)
{
	auto *w = new QWidget;
	auto *l = new QVBoxLayout(w);
	l->setContentsMargins(0, 0, 0, 0);
	l->setSpacing(0);
	const QByteArray base = QByteArray("Knob.") + key;
	const QString title = T(base.constData());
	auto *knob = new Knob(param(key), title, color, diameter);
	knob->setToolTip(T((base + "Tip").constData()) + "\n" + T("Studio.KnobTip"));
	auto *name = new QLabel(title);
	name->setObjectName("ssKnobName");
	name->setAlignment(Qt::AlignCenter);
	auto *value = new QLabel;
	value->setObjectName("ssKnobValue");
	value->setAlignment(Qt::AlignCenter);
	l->addWidget(knob, 0, Qt::AlignHCenter);
	l->addWidget(name);
	l->addWidget(value);
	dials.insert(key, {knob, value});
	connect(knob, &Knob::turned, this, [this, knob, value](float v) {
		state.params.*knob->info.field = v;
		value->setText(knob->text());
		changed();
	});
	return w;
}

/* Satu modul: sakelar, satu kenop besar untuk hal terpenting, lalu kenop kecil untuk rincian. */
QFrame *StudioWindow::card(const char *title, const char *hint, const char *onKey, const QColor &color, const char *mainKey,
			   std::initializer_list<const char *> smallKeys, QWidget *extra)
{
	auto *f = new QFrame;
	f->setObjectName("ssCard");
	auto *l = new QVBoxLayout(f);
	l->setContentsMargins(8, 8, 8, 8);
	l->setSpacing(5);
	auto *head = new QHBoxLayout;
	auto *name = new QLabel(T(title));
	name->setObjectName("ssTitle");
	name->setProperty("tone", color);
	head->addWidget(name, 1);
	f->setToolTip(T(hint));
	if (onKey) {
		auto *sw = new Switch(color);
		sw->setAccessibleName(T(title));
		sw->setToolTip(T("Studio.SwitchTip"));
		head->addWidget(sw);
		switches.insert(onKey, sw);
		connect(sw, &QAbstractButton::toggled, this, [this, sw, key = QString(onKey)](bool on) {
			if (filling)
				return;
			state.params.*param(key).field = on;
			changed();
			showState();
		});
	}
	l->addLayout(head);
	l->addWidget(dial(mainKey, color, 72));
	if (extra)
		l->addWidget(extra);
	auto *small = new QGridLayout;
	small->setSpacing(4);
	int i = 0;
	for (const char *key : smallKeys) {
		const bool alone = i % 2 == 0 && i + 1 == (int)smallKeys.size(); /* yang sendirian ditaruh di tengah */
		small->addWidget(dial(key, color, 38), i / 2, i % 2, 1, alone ? 2 : 1);
		i++;
	}
	small->setColumnStretch(0, 1);
	small->setColumnStretch(1, 1);
	l->addLayout(small);
	l->addStretch(1);
	cards << f;
	return f;
}

void StudioWindow::buildUi()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);
	outer->addWidget(header());
	emptyLabel = new QLabel(T("Voice.Empty"));
	emptyLabel->setObjectName("ssEmpty");
	emptyLabel->setAlignment(Qt::AlignCenter);
	emptyLabel->setWordWrap(true);
	outer->addWidget(emptyLabel, 1);

	scroll = new QScrollArea;
	scroll->setObjectName("ssScroll");
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	body = new QWidget;
	body->setObjectName("ssBody");
	grid = new QGridLayout(body);
	grid->setContentsMargins(12, 12, 12, 12);
	grid->setSpacing(8);
	scroll->setWidget(body);
	outer->addWidget(scroll, 1);

	denoiseBox = new QCheckBox(T("Studio.Denoise"));
	denoiseBox->setToolTip(T("Studio.DenoiseTip"));
	modelBox = combo("Studio.Model", 60);
	for (const char *key : {"Model.Tube", "Model.Transformer", "Model.Tape"})
		modelBox->addItem(T(key));
	modelBox->setToolTip(T("Studio.ModelTip"));

	/* Urutan kartu = urutan suara diolah. */
	card("Card.Clean", "Card.CleanTip", "clean_on", QColor("#4FB3E8"), "lowcut", {"deess"}, denoiseBox);
	card("Card.Tone", "Card.ToneTip", "tone_on", QColor("#34D3B4"), "presence", {"bass", "mud", "air"});
	card("Card.Comp", "Card.CompTip", "comp_on", QColor("#8FCB5A"), "ratio", {"threshold", "level", "attack", "release"});
	card("Card.Amp", "Card.AmpTip", "amp_on", QColor("#F2A33C"), "drive", {"gain", "blend"}, modelBox);
	card("Card.Room", "Card.RoomTip", "room_on", QColor("#B58CF0"), "wet", {"decay", "size", "predelay", "bright"});
	card("Card.Out", "Card.OutTip", nullptr, QColor("#F07C8B"), "volume", {"width"});

	for (QWidget *w : std::initializer_list<QWidget *>{micBox, presetBox, deviceBox, modelBox})
		w->installEventFilter(this);
	connect(micBox, &QComboBox::currentIndexChanged, this, [this] {
		if (filling)
			return;
		compareButton->setChecked(false);
		mic = micBox->currentData().toString();
		loadMic();
	});
	connect(presetBox, &QComboBox::currentIndexChanged, this, &StudioWindow::pickPreset);
	connect(deviceBox, &QComboBox::currentIndexChanged, this, &StudioWindow::pickDevice);
	connect(modelBox, &QComboBox::currentIndexChanged, this, [this](int i) {
		if (filling)
			return;
		state.params.model = (float)i;
		changed();
	});
	connect(denoiseBox, &QCheckBox::toggled, this, [this](bool on) {
		if (filling)
			return;
		state.params.denoise = on;
		changed();
	});
	connect(monitorButton, &QPushButton::clicked, this, &StudioWindow::setMonitor);
	connect(compareButton, &QPushButton::toggled, this, [this](bool on) {
		OBSSourceAutoRelease s = source();
		Voice::setBypass(s, on);
	});
	connect(resetButton, &QPushButton::clicked, this, [this] {
		state.params = basePreset();
		changed();
		showState();
	});
	connect(saveButton, &QPushButton::clicked, this, &StudioWindow::saveAs);
	connect(deleteButton, &QPushButton::clicked, this, &StudioWindow::deletePreset);
}

void StudioWindow::arrange()
{
	const int room = width() - 24;
	const int n = room >= 6 * CARD_WIDTH + 40 ? 6 : 3;
	if (n == columns)
		return;
	columns = n;
	for (QFrame *c : cards)
		grid->removeWidget(c);
	for (int i = 0; i < cards.size(); i++)
		grid->addWidget(cards[i], i / n, i % n);
	for (int i = 0; i < 6; i++)
		grid->setColumnStretch(i, i < n ? 1 : 0);
}

void StudioWindow::resizeEvent(QResizeEvent *e)
{
	QDialog::resizeEvent(e);
	arrange();
}

void StudioWindow::hideEvent(QHideEvent *e)
{
	/* Jangan sampai suara asli tetap terpakai setelah jendela ditutup. */
	compareButton->setChecked(false);
	ticker.stop();
	QDialog::hideEvent(e);
}

bool StudioWindow::eventFilter(QObject *o, QEvent *e)
{
	if (e->type() == QEvent::Wheel) {
		e->ignore();
		return true;
	}
	return QDialog::eventFilter(o, e);
}

void StudioWindow::applyStyle()
{
	const bool dark = parentWidget()->palette().color(QPalette::Window).lightness() < 128;
	QString qss = R"(
#ElQurraSound { background: BACK; }
#ssScroll, #ssBody { background: transparent; }
#ssHeader { background: rgba(INK,0.045); border: none; border-bottom: 1px solid rgba(INK,0.09); }
#ssField, #ssKnobValue, #ssEmpty { color: rgba(INK,0.62); background: transparent; }
#ssKnobValue { font-size: 8pt; }
#ssKnobName { background: transparent; font-size: 8pt; }
#ssTitle { font-weight: 700; background: transparent; }
#ssStatus { color: AMBER; background: transparent; font-size: 8pt; }
#ssCard { background: rgba(INK,0.05); border: 1px solid rgba(INK,0.08); border-radius: 9px; }
#ssCard QWidget { background-color: transparent; }
#ssCard QComboBox { background-color: rgba(INK,0.1); }
#ElQurraSound QComboBox { min-height: 20px; padding: 3px 6px; margin: 0; }
#ssButton { min-height: 20px; padding: 3px 10px; margin: 0; border-radius: 6px; border: 1px solid rgba(INK,0.16); background: rgba(INK,0.06); }
#ssButton:hover { background: rgba(INK,0.13); }
#ssButton:focus { border-color: rgba(INK,0.75); }
#ssButton:disabled { color: rgba(INK,0.35); }
#ssButton:checked { background: TEAL; border-color: TEAL; color: DARKINK; }
)";
	qss.replace("BACK", dark ? "#1D1F26" : "#F2F3F6")
		.replace("DARKINK", dark ? "#06281F" : "#FFFFFF")
		.replace("INK", dark ? "255,255,255" : "0,0,0")
		.replace("TEAL", dark ? "#34D3B4" : "#0B7F6A")
		.replace("AMBER", dark ? "#F5B94A" : "#8F5A00");
	setStyleSheet(fontSizes(qss));
	for (QFrame *c : cards) {
		auto *l = c->findChild<QLabel *>("ssTitle");
		const QColor tone = l->property("tone").value<QColor>();
		l->setStyleSheet(QString("color: %1;").arg((dark ? tone : tone.darker(210)).name()));
	}
}

/* ---- data ---- */

void StudioWindow::openFor(const QString &uuid)
{
	if (!uuid.isEmpty())
		mic = uuid;
	show();
	refresh();
	raise();
	activateWindow();
	ticker.start();
}

void StudioWindow::refresh()
{
	filling = true;
	micBox->clear();
	obs_enum_sources(
		[](void *p, obs_source_t *s) {
			const uint32_t flags = obs_source_get_output_flags(s);
			if ((flags & OBS_SOURCE_AUDIO) && !(flags & OBS_SOURCE_COMPOSITE) && !obs_source_removed(s))
				static_cast<QComboBox *>(p)->addItem(QString::fromUtf8(obs_source_get_name(s)),
								     QString::fromUtf8(obs_source_get_uuid(s)));
			return true;
		},
		micBox);
	int at = micBox->findData(mic);
	if (at < 0) {
		/* Pilih mic dulu, bukan suara komputer. */
		for (int i = 0; i < micBox->count() && at < 0; i++) {
			OBSSourceAutoRelease s = obs_get_source_by_uuid(micBox->itemData(i).toString().toUtf8().constData());
			if (s && strstr(obs_source_get_unversioned_id(s), "input"))
				at = i;
		}
		at = std::max(at, 0);
	}
	micBox->setCurrentIndex(micBox->count() ? at : -1);
	mic = micBox->currentData().toString();
	filling = false;
	emptyLabel->setVisible(mic.isEmpty());
	scroll->setVisible(!mic.isEmpty());
	fillDevices();
	loadMic();
}

void StudioWindow::loadMic()
{
	OBSSourceAutoRelease s = source();
	state = Voice::state(s);
	if (s && isVisible())
		Voice::ensure(s);
	fillPresets();
	showState();
}

VoiceParams StudioWindow::basePreset() const
{
	if (state.preset.startsWith(PresetStore::PREFIX)) {
		const auto mine = PresetStore::all();
		const QString name = state.preset.mid(PresetStore::PREFIX.size());
		return mine.contains(name) ? mine[name] : state.params;
	}
	const VoicePreset *p = builtinPreset(state.preset.toStdString());
	return p ? p->p : VoiceParams();
}

void StudioWindow::fillPresets()
{
	filling = true;
	presetBox->clear();
	for (const VoicePreset &p : voicePresets())
		presetBox->addItem(T(p.name), p.id);
	const auto mine = PresetStore::all();
	if (!mine.isEmpty())
		presetBox->insertSeparator(presetBox->count());
	for (auto it = mine.begin(); it != mine.end(); ++it)
		presetBox->addItem(it.key(), PresetStore::PREFIX + it.key());
	/* Preset yang filenya hilang, misalnya koleksi dari komputer lain: suaranya tetap utuh. */
	if (presetBox->findData(state.preset) < 0)
		presetBox->addItem(state.preset.mid(PresetStore::PREFIX.size()), state.preset);
	presetBox->setCurrentIndex(presetBox->findData(state.preset));
	filling = false;
}

void StudioWindow::showState()
{
	const VoiceParams base = basePreset();
	const VoiceParams &p = state.params;
	filling = true;
	for (const Dial &d : dials) {
		d.knob->setReal(p.*d.knob->info.field);
		d.knob->setHome(base.*d.knob->info.field);
		d.value->setText(d.knob->text());
	}
	for (auto it = switches.begin(); it != switches.end(); ++it) {
		const bool on = p.*param(it.key()).field > 0.5f;
		it.value()->setChecked(on);
		QWidget *c = it.value()->parentWidget();
		for (Knob *k : c->findChildren<Knob *>())
			k->setEnabled(on);
		for (QLabel *l : c->findChildren<QLabel *>())
			if (l->objectName() != "ssTitle")
				l->setEnabled(on);
	}
	modelBox->setCurrentIndex((int)p.model);
	modelBox->setEnabled(p.ampOn);
	denoiseBox->setChecked(p.denoise > 0.5f);
	denoiseBox->setEnabled(p.cleanOn);
	filling = false;
	showStatus();
}

/* Tombol preset dan tombol dengar mengikuti keadaan sebenarnya. */
void StudioWindow::showStatus()
{
	OBSSourceAutoRelease s = source();
	const bool own = state.preset.startsWith(PresetStore::PREFIX);
	const bool edited = !sameParams(state.params, basePreset());
	const int at = presetBox->currentIndex();
	if (at >= 0) {
		const VoicePreset *b = builtinPreset(state.preset.toStdString());
		const QString name = b ? T(b->name) : state.preset.mid(PresetStore::PREFIX.size());
		presetBox->setItemText(at, edited ? name + " (" + T("Studio.Edited") + ")" : name);
	}
	resetButton->setEnabled(edited);
	saveButton->setEnabled(s && (edited || own));
	deleteButton->setVisible(own);

	const bool on = s && obs_source_get_monitoring_type(s) != OBS_MONITORING_TYPE_NONE;
	monitorButton->setChecked(on);
	monitorButton->setEnabled(s && obs_audio_monitoring_available());
	compareButton->setEnabled(s);

	/* Audio Desktop di perangkat yang sama ikut menangkap suara monitor, jadi suaranya dobel di rekaman. */
	struct Loop {
		const char *device;
		bool found;
	} loop = {nullptr, false};
	const char *name = nullptr;
	obs_get_audio_monitoring_device(&name, &loop.device);
	if (on)
		obs_enum_sources(
			[](void *p, obs_source_t *src) {
				auto *l = static_cast<Loop *>(p);
				const char *type = obs_source_get_unversioned_id(src);
				if ((!strcmp(type, "wasapi_output_capture") || !strcmp(type, "coreaudio_output_capture") ||
				     !strcmp(type, "sck_audio_capture")) &&
				    !obs_source_muted(src)) {
					OBSDataAutoRelease d = obs_source_get_settings(src);
					const char *id = obs_data_get_string(d, "device_id");
					l->found |= !l->device || !*id || !strcmp(id, l->device) || !strcmp(id, "default") ||
						    !strcmp(l->device, "default");
				}
				return true;
			},
			&loop);
	onAir = s && obs_source_active(s);
	const QString note = on && !onAir ? T("Studio.NotActive") : loop.found ? T("Studio.LoopWarning") : on ? T("Studio.HeadphoneNote") : QString();
	statusLabel->setText(note);
	statusLabel->setVisible(!note.isEmpty());
}

void StudioWindow::changed()
{
	OBSSourceAutoRelease s = source();
	Voice::apply(s, state);
	saveTimer.start();
	showStatus();
}

void StudioWindow::pickPreset()
{
	if (filling || presetBox->currentIndex() < 0)
		return;
	state.preset = presetBox->currentData().toString();
	state.params = basePreset();
	changed();
	fillPresets();
	showState();
}

/* ---- preset sendiri ---- */

void StudioWindow::saveAs()
{
	const bool own = state.preset.startsWith(PresetStore::PREFIX);
	const QString suggest = own ? state.preset.mid(PresetStore::PREFIX.size()) : QString();
	bool ok = false;
	const QString name = QInputDialog::getText(this, T("Studio.Save"), T("Studio.SaveName"), QLineEdit::Normal, suggest, &ok)
				     .trimmed()
				     .left(40);
	if (!ok || name.isEmpty())
		return;
	/* Menimpa preset yang sedang dipakai memang maksudnya; menimpa yang lain harus ditanya dulu. */
	if (name != suggest && PresetStore::all().contains(name) &&
	    !confirm(this, "Studio.Replace", T("Studio.Overwrite").arg(name)))
		return;
	savePreset(name);
}

void StudioWindow::savePreset(const QString &name)
{
	if (!PresetStore::save(name, state.params)) {
		QMessageBox::warning(this, T("Studio.Save"), T("Studio.SaveFailed"));
		return;
	}
	state.preset = PresetStore::PREFIX + name;
	changed();
	fillPresets();
	showState();
}

void StudioWindow::deletePreset()
{
	const QString name = state.preset.mid(PresetStore::PREFIX.size());
	if (!confirm(this, "Studio.Delete", T("Studio.DeleteAsk").arg(name)))
		return;
	PresetStore::remove(name);
	/* Suaranya tidak berubah tiba-tiba: setelan tetap, hanya nama presetnya yang lepas. */
	state.preset = "none";
	changed();
	fillPresets();
	showState();
}

/* ---- headphone ---- */

void StudioWindow::setMonitor(bool on)
{
	OBSSourceAutoRelease s = source();
	if (!s)
		return;
	obs_source_set_monitoring_type(s, on ? OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT : OBS_MONITORING_TYPE_NONE);
	saveTimer.start();
	showStatus();
}

void StudioWindow::fillDevices()
{
	filling = true;
	deviceBox->clear();
	deviceBox->addItem(T("Studio.DefaultDevice"), "default");
	obs_enum_audio_monitoring_devices(
		[](void *p, const char *name, const char *id) {
			static_cast<QComboBox *>(p)->addItem(QString::fromUtf8(name), QString::fromUtf8(id));
			return true;
		},
		deviceBox);
	const char *name = nullptr, *id = nullptr;
	obs_get_audio_monitoring_device(&name, &id);
	deviceBox->setCurrentIndex(std::max(0, deviceBox->findData(QString::fromUtf8(id ? id : "default"))));
	filling = false;
}

void StudioWindow::pickDevice()
{
	if (filling || deviceBox->currentIndex() < 0)
		return;
	const QByteArray name = deviceBox->currentText().toUtf8(), id = deviceBox->currentData().toString().toUtf8();
	if (!obs_set_audio_monitoring_device(name.constData(), id.constData()))
		return;
	/* Sama dengan pilihan di Pengaturan OBS > Audio, jadi tetap berlaku setelah OBS dibuka lagi. */
	config_t *cfg = obs_frontend_get_profile_config();
	config_set_string(cfg, "Audio", "MonitoringDeviceName", name.constData());
	config_set_string(cfg, "Audio", "MonitoringDeviceId", id.constData());
	config_save_safe(cfg, "tmp", nullptr);
	showStatus();
}

void StudioWindow::tick()
{
	OBSSourceAutoRelease s = source();
	inBar->setDb(s ? Voice::level(s, 0) : -120);
	outBar->setDb(s ? Voice::outLevel(s) : -120);
	if (s && (onAir != obs_source_active(s) ||
		  monitorButton->isChecked() != (obs_source_get_monitoring_type(s) != OBS_MONITORING_TYPE_NONE)))
		showStatus();
}
