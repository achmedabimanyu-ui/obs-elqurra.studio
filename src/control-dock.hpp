#pragma once
#include "config-manager.hpp"
#include "hdmi-router.hpp"
#include "iso-recorder.hpp"
#include <obs-frontend-api.h>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QList>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

/* Label yang memotong teks panjang dengan "…" supaya dock tetap bisa sempit. */
class ElideLabel : public QLabel {
public:
	using QLabel::QLabel;
	QSize minimumSizeHint() const override { return {40, QLabel::minimumSizeHint().height()}; }

protected:
	void paintEvent(QPaintEvent *) override;
};

/* Satu baris source: centang, nama, keterangan, status. */
class SourceRow : public QFrame {
	Q_OBJECT
public:
	SourceRow(const QString &uuid, QWidget *parent = nullptr);
	void setSource(const QString &name, const QString &detail);
	void setInfo(const IsoInfo &info, const QString &detail);
	void setLocked(bool locked);

	const QString uuid;
	QCheckBox *check;

signals:
	void toggled(bool on);

protected:
	void mouseReleaseEvent(QMouseEvent *e) override;

private:
	ElideLabel *name;
	ElideLabel *sub;
	QLabel *pill;
	bool locked = false;
};

class OutputRow; /* didefinisikan di control-dock.cpp */

class ControlDock : public QWidget {
	Q_OBJECT
public:
	explicit ControlDock(QWidget *parent = nullptr);
	~ControlDock() override;

	void frontendEvent(enum obs_frontend_event event);
	void saveLoad(obs_data_t *data, bool saving);

private:
	void buildUi();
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
	void setAll(bool on);
	QString fillScenes(QComboBox *box, const QString &wanted);
	QString fillScreens(QComboBox *box, const QString &wanted);
	static QScreen *screenByName(const QString &name);
	static void onSourceSignal(void *param, calldata_t *cd);
	static void onSourceRemove(void *param, calldata_t *cd);

	Settings settings;
	HdmiRouter router;
	IsoRecorder recorder;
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
	QLabel *countLabel, *emptyLabel, *messageLabel, *diskLabel, *timeLabel;
	ElideLabel *folderLabel;
	QToolButton *allButton, *settingsButton, *openFolderButton;
	QWidget *settingsPanel;
	QVBoxLayout *rowsLayout, *outputsLayout;
	QMap<QString, SourceRow *> rows;
	QList<OutputRow *> outputRows;
};
