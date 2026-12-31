#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTcpServer>
#include <QTimer>
#include <functional>

class QTcpSocket;

/* Server kecil untuk remot HP: mengirim satu halaman, menerima perintah, dan mengabarkan keadaan terbaru.
 * Hanya jalan kalau dinyalakan pengguna. Semua perintah butuh kunci dari kode QR atau PIN. */
class RemoteServer : public QObject {
	Q_OBJECT
public:
	explicit RemoteServer(QObject *parent = nullptr);

	std::function<QByteArray()> state;              /* keadaan lengkap, JSON satu baris */
	std::function<QByteArray()> levels;             /* keras suara mic, JSON satu baris */
	std::function<void(const QJsonObject &)> act;   /* jalankan perintah */
	std::function<bool(int)> wantFrame;             /* HP meminta gambar; false kalau tidak ada */

	void load();                /* baca pengaturan, lalu nyala kalau terakhir dinyalakan */
	bool setEnabled(bool on);   /* false kalau tidak ada port yang bisa dipakai */
	void stop();                /* berhenti tanpa mengubah pengaturan, dipakai saat OBS keluar */
	void renew();               /* kode baru; semua HP harus menyambung ulang */
	void poke();                /* ada perubahan, kirim sekarang */
	void pushFrame(int view, const QByteArray &jpeg);
	void clearFrame(int view);

	static constexpr int VIEWS = 2;

	bool active() const { return server.isListening(); }
	int port() const { return server.serverPort(); }
	QString pin() const { return pinCode; }
	QString key() const { return secret; }
	int phones() const;

signals:
	void changed(); /* nyala, mati, atau jumlah HP berubah */

private:
	struct Client {
		QByteArray in;
		bool stream = false;
		QElapsedTimer idle;
	};
	struct Frame {
		QByteArray jpeg;
		int number = 0;
		QList<QTcpSocket *> waiting; /* HP yang menunggu gambar berikutnya */
	};
	bool listen();
	void save() const;
	void accept();
	void read(QTcpSocket *socket);
	void handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &path, const QByteArray &sentKey,
		    const QByteArray &body);
	void reply(QTcpSocket *socket, int code, const QByteArray &type, const QByteArray &body, const QByteArray &extra = {});
	void askFrame(QTcpSocket *socket, const QByteArray &path);
	void sendFrame(QTcpSocket *socket, const Frame &frame);
	void pair(QTcpSocket *socket, const QByteArray &body);
	void broadcast(const QByteArray &line);
	void pushState(bool always = false);
	void cleanIdle();

	QTcpServer server;
	QHash<QTcpSocket *, Client> clients;
	Frame frames[VIEWS];
	QTimer stateTimer, levelTimer, idleTimer;
	QByteArray lastState, lastLevels;
	QElapsedTimer lastSent, lockedSince;
	QString pinCode, secret, bindTo;
	int wantedPort = 4477;
	int wrongPins = 0;
	bool enabled = false;
	bool poked = false;
};
