#pragma once
#include "knob.hpp"
#include "voice-filter.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QGridLayout>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>

/* Studio Suara: atur suara satu mic dengan kenop, simpan jadi preset, dan dengarkan di headphone. */
class StudioWindow : public QDialog {
	Q_OBJECT
public:
	explicit StudioWindow(QWidget *parent);
	void openFor(const QString &micUuid = QString()); /* kosong = mic terakhir */
	void refresh();    /* daftar source berubah */
	void reload();     /* suara diubah dari luar jendela ini */
	void applyStyle(); /* tema OBS berubah */

protected:
	void resizeEvent(QResizeEvent *e) override;
	void hideEvent(QHideEvent *e) override;
	bool eventFilter(QObject *o, QEvent *e) override;

private:
	struct Dial {
		Knob *knob;
		QLabel *value;
	};
	void buildUi();
	QWidget *header();
	QFrame *card(const char *title, const char *hint, const char *onKey, const QColor &color, const char *mainKey,
		     std::initializer_list<const char *> smallKeys, QWidget *extra = nullptr);
	QWidget *dial(const char *key, const QColor &color, int diameter);
	void arrange();
	void loadMic();
	void showState();
	void showStatus();
	void fillPresets();
	void fillDevices();
	void changed();
	void pickPreset();
	VoiceParams basePreset() const;
	void saveAs();
	void savePreset(const QString &name);
	void deletePreset();
	void setMonitor(bool on);
	void pickDevice();
	void tick();
	OBSSourceAutoRelease source() const;

	QString mic;
	Voice::State state;
	bool filling = false;
	bool onAir = false; /* mic sedang dipakai scene yang tampil */
	int columns = 0;

	QComboBox *micBox, *presetBox, *deviceBox, *modelBox;
	QPushButton *monitorButton, *compareButton, *saveButton, *resetButton, *deleteButton;
	QCheckBox *denoiseBox;
	QLabel *statusLabel, *emptyLabel;
	LevelBar *inBar, *outBar;
	QScrollArea *scroll;
	QWidget *body;
	QGridLayout *grid;
	QList<QFrame *> cards;
	QMap<QString, Dial> dials;
	QMap<QString, Switch *> switches;
	QTimer ticker, saveTimer;
};
