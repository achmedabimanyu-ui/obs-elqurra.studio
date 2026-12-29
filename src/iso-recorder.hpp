#pragma once
#include "config-manager.hpp"
#include "guide-audio.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <memory>
#include <vector>

enum class IsoStatus { Standby, Recording, Saving, Error };

struct EncoderChoice {
	QString id;
	QString label;
};

struct IsoInfo {
	IsoStatus status = IsoStatus::Standby;
	QString error;
	QString encoder;
	uint64_t bytes = 0;
	uint32_t skippedFrames = 0;
	bool fellBack = false;
};

/* Merekam tiap source ke file sendiri. Semua fungsi publik dipanggil dari UI thread. */
class IsoRecorder : public QObject {
	Q_OBJECT
public:
	explicit IsoRecorder(QObject *parent = nullptr);
	~IsoRecorder() override;

	static std::vector<EncoderChoice> encoders();
	static qint64 freeBytes(const QString &folder);

	/* false kalau tidak ada satu pun yang mulai; alasannya di error */
	bool start(const Settings &settings, QString &error);
	void stop();     /* rapi, tidak memblokir */
	void stopSync(); /* tunggu file ditutup; untuk ganti koleksi / OBS keluar */
	void sourceRemoved(const QString &uuid);

	bool active() const { return running; }
	bool stopping() const { return stopRequested; }
	qint64 elapsedMs() const { return running ? clock.elapsed() : 0; }
	IsoInfo info(const QString &uuid) const;
	void clearErrors();

signals:
	void changed();
	void diskFull();
	void finished(int saved, const QStringList &problems);

private:
	struct Item;
	bool build(Item &item, const Settings &settings, const QString &encoderId, const QString &path);
	static void onStop(void *param, calldata_t *cd);
	Q_INVOKABLE void handleStop(quint64 id, int code, const QString &error);
	void finishIfDone();
	void checkDisk();

	std::vector<std::unique_ptr<Item>> items;
	GuideAudio guide;
	QTimer diskTimer;
	QTimer forceTimer;
	QElapsedTimer clock;
	QString folder;
	quint64 nextId = 1;
	bool running = false;
	bool stopRequested = false;
};
