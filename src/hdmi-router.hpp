#pragma once
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QScreen>
#include <QString>

class OutputWindow;

/* Menampilkan satu scene layar penuh di tiap layar pilihan, lepas dari Program.
 * Satu layar hanya bisa dipakai satu output. */
class HdmiRouter : public QObject {
	Q_OBJECT
public:
	explicit HdmiRouter(QObject *parent = nullptr);
	~HdmiRouter() override;

	bool open(QScreen *screen, const QString &sceneUuid); /* kalau layar sudah dipakai, scene-nya diganti */
	bool setScene(const QString &screenName, const QString &sceneUuid);
	void close(const QString &screenName);
	void closeAll();
	void shutdown(); /* tutup seketika, dipakai saat OBS keluar */
	bool isOpen(const QString &screenName) const;
	static QString screenKey(QScreen *screen); /* nama unik tiap layar */

signals:
	void changed();
	void screenLost(const QString &screenName);

private:
	QMap<QString, QPointer<OutputWindow>> windows; /* screenKey() -> jendela */
};
