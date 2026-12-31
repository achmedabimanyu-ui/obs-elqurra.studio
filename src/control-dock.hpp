#pragma once
#include "auto-switch.hpp"
#include "config-manager.hpp"
#include "hdmi-router.hpp"
#include "iso-recorder.hpp"
#include "remote-control.hpp"
#include "remote-window.hpp"
#include "studio-window.hpp"
#include <obs-frontend-api.h>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QList>
#include <QMap>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

/* Label yang memotong teks panjang dengan "…" supaya dock tetap bisa sempit. */
class ElideLabel : public QLabel {
public:
	using QLabel::QLabel;
	QSize minimumSizeHint() const override { return {40, QLabel::minimumSizeHint().height()}; }
	QString brief; /* dipakai kalau teks lengkap tidak muat */

protected:
	void paintEvent(QPaintEvent *) override;
};

/* Satu kamera: centang, nama, tanda status. Rincian ada di tooltip. */
class SourceRow : public QFrame {
	Q_OBJECT
public:
	SourceRow(const QString &uuid, QWidget *parent = nullptr);
	void setName(const QString &name, const QString &brief);
	void setInfo(const IsoInfo &info, const QString &detail, bool hasPicture);
	void setLocked(bool locked);

	const QString uuid;
	QCheckBox *check;

signals:
	void toggled(bool on);

protected:
	void mouseReleaseEvent(QMouseEvent *e) override;

private:
	ElideLabel *name;
	QLabel *mark;
	bool locked = false;
};

class OutputRow; /* didefinisikan di control-dock.cpp */
class TalkerRow;

class ControlDock : public QWidget {
	Q_OBJECT
public:
	explicit ControlDock(QWidget *parent = nullptr);
	~ControlDock() override;
	void init(); /* panggil setelah dock terpasang di OBS */

	void frontendEvent(enum obs_frontend_event event);
	void saveLoad(obs_data_t *data, bool saving);
	void openStudio(obs_source_t *source = nullptr);

protected:
	void resizeEvent(QResizeEvent *e) override;
	bool eventFilter(QObject *o, QEvent *e) override;

private:
	void buildUi();
	QWidget *buildMainPage();
	QWidget *buildSetupPage();
	QWidget *buildTalkTab();
	void showSetup(bool on);
	void showSetupTab(int tab);
	void relayout();
	void placeMessage();
	void placeSources();
	QString recordText() const;
	void applyStyle();
	void shutdown();
	void showOnStart();
	void scheduleRefresh();
	void scheduleSave();
	void refreshAll();
	void refreshSources();
	void refreshScenes();
	void refreshScreens();
	void refreshGuides();
	void refreshEncoders();
	void refreshTalkers();
	void resizeTalkers(int count);
	void changedTalk();
	void toggleAuto();
	void showLevels();
	void syncState();
	void tick();
	void watchLoad();
	void showMessage(const QString &text, bool isError);
	void changedSetting();
	QList<OutputCfg> rowsAsOutputs() const;
	void applyOutputs(const QList<OutputCfg> &cfg);
	void addOutputRow();
	void resizeOutputs(int count);
	static QString defaultOutputName(int index);
	bool startOutput(OutputRow *row);
	void stopOutput(OutputRow *row);
	void stopAllOutputs();
	void toggleOutput(OutputRow *row);
	void moveOutput(OutputRow *row);
	bool screenBusy(const QString &name, const OutputRow *except) const;
	void toggleRecording();
	void remoteState(QJsonObject &root) const;
	void remoteDo(const QJsonObject &command);
	void openRemote();
	void setAll(bool on);
	QString fillScenes(QComboBox *box, const QString &wanted);
	QString fillScreens(QComboBox *box, const QString &wanted);
	static QScreen *screenByName(const QString &name);
	static void onSourceSignal(void *param, calldata_t *cd);
	static void onSourceRemove(void *param, calldata_t *cd);

	Settings settings;
	HdmiRouter router;
	IsoRecorder recorder;
	AutoSwitch autoSwitch;
	RemoteControl remote;
	int messageCount = 0; /* supaya HP tahu ada pesan baru walau tulisannya sama */
	QTimer levelTimer; /* lampu suara di tab Podcast, jalan hanya saat tab itu terlihat */
	QTimer ticker;
	QTimer refreshTimer;
	QTimer saveTimer;
	bool closed = false;
	bool filling = false;
	uint32_t lastTotal = 0, lastLagged = 0;
	int slowSeconds = 0;

	QComboBox *guideBox, *encoderBox, *qualityBox;
	QSpinBox *diskSpin, *outputCountSpin;
	QPushButton *recordButton, *folderButton;
	QLabel *emptyLabel, *messageLabel, *liveLabel;
	ElideLabel *folderLabel, *diskLabel;
	QToolButton *allButton, *settingsButton, *openFolderButton, *soundButton, *remoteButton;
	QList<QToolButton *> tabs;
	QList<QWidget *> tabPages;
	QScrollArea *scroll = nullptr; /* ada setelah init() */
	QFrame *bar;
	QWidget *mainPage, *setupPage;
	QVBoxLayout *talkLayout;
	StudioWindow *studio = nullptr; /* dibuat saat pertama dibuka */
	RemoteWindow *remoteWindow = nullptr;
	QList<TalkerRow *> talkerRows;
	QSpinBox *talkerCountSpin;
	QDoubleSpinBox *holdSpin, *shotSpin;
	QComboBox *wideBox;
	QToolButton *autoButton; /* di halaman utama, muncul setelah mic pembicara dipilih */
	QBoxLayout *split; /* kamera dan output: bertumpuk, atau berdampingan kalau dock lebar */
	QGridLayout *rowsLayout;
	QVBoxLayout *outputsLayout, *setupOutputsLayout;
	QMap<QString, SourceRow *> rows;
	QList<SourceRow *> rowOrder; /* urutan tampil */
	int sourceColumns = 2;
	bool compact = false; /* dock sangat sempit: tombol output cukup ikon */
	QList<OutputRow *> outputRows;
};
