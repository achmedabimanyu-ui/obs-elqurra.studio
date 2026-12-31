#include "remote-server.hpp"
#include <obs-module.h>
#include <obs.hpp>
#include <util/platform.h>
#include <util/util.hpp>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <utility>

static constexpr int MAX_CLIENTS = 32;
static constexpr int MAX_REQUEST = 16 * 1024;
static constexpr int MAX_BACKLOG = 256 * 1024;
static constexpr int PIN_TRIES = 5;
static constexpr int PIN_LOCK_MS = 60000;

static QString randomText(const char *letters, int count)
{
	const QByteArray from(letters);
	QString text;
	for (int i = 0; i < count; i++)
		text += QChar(from[(int)QRandomGenerator::system()->bounded((int)from.size())]);
	return text;
}

/* Lama membandingkan tidak bergantung pada huruf yang cocok. */
static bool same(const QByteArray &a, const QByteArray &b)
{
	if (a.size() != b.size() || a.isEmpty())
		return false;
	int diff = 0;
	for (int i = 0; i < a.size(); i++)
		diff |= a[i] ^ b[i];
	return diff == 0;
}

RemoteServer::RemoteServer(QObject *parent) : QObject(parent)
{
	connect(&server, &QTcpServer::newConnection, this, &RemoteServer::accept);
	stateTimer.setInterval(200);
	connect(&stateTimer, &QTimer::timeout, this, [this] { pushState(); });
	levelTimer.setInterval(100);
	connect(&levelTimer, &QTimer::timeout, this, [this] {
		const QByteArray now = levels();
		if (now != lastLevels)
			broadcast(lastLevels = now);
	});
	idleTimer.setInterval(5000);
	connect(&idleTimer, &QTimer::timeout, this, &RemoteServer::cleanIdle);
}

/* ---- pengaturan ---- */

void RemoteServer::load()
{
	BPtr<char> file = obs_module_config_path("remote.json");
	OBSDataAutoRelease data = file && os_file_exists(file) ? obs_data_create_from_json_file_safe(file, "bak") : nullptr;
	if (data) {
		enabled = obs_data_get_bool(data, "enabled");
		pinCode = QString::fromUtf8(obs_data_get_string(data, "pin"));
		secret = QString::fromUtf8(obs_data_get_string(data, "key"));
		bindTo = QString::fromUtf8(obs_data_get_string(data, "bind")); /* kosong = semua jaringan */
		const int port = (int)obs_data_get_int(data, "port");
		if (port > 1023 && port < 65526)
			wantedPort = port;
	}
	if (pinCode.size() != 6 || secret.size() != 16)
		renew();
	if (enabled && !listen())
		blog(LOG_WARNING, "[el-qurra-studio] remote: no free port near %d", wantedPort);
}

void RemoteServer::save() const
{
	BPtr<char> dir = obs_module_config_path("");
	BPtr<char> file = obs_module_config_path("remote.json");
	if (!dir || !file || os_mkdirs(dir) == MKDIR_ERROR)
		return;
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_bool(data, "enabled", enabled);
	obs_data_set_string(data, "pin", pinCode.toUtf8().constData());
	obs_data_set_string(data, "key", secret.toUtf8().constData());
	obs_data_set_int(data, "port", wantedPort);
	if (!bindTo.isEmpty())
		obs_data_set_string(data, "bind", bindTo.toUtf8().constData());
	obs_data_save_json_safe(data, file, "tmp", "bak");
}

void RemoteServer::renew()
{
	pinCode = randomText("0123456789", 6);
	secret = randomText("ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789", 16);
	save();
	for (QTcpSocket *s : clients.keys())
		s->abort();
	emit changed();
}

bool RemoteServer::listen()
{
	const QHostAddress address = bindTo.isEmpty() ? QHostAddress(QHostAddress::AnyIPv4) : QHostAddress(bindTo);
	for (int i = 0; i < 10; i++)
		if (server.listen(address, (quint16)(wantedPort + i)))
			break;
	if (!server.isListening())
		return false;
	idleTimer.start();
	blog(LOG_INFO, "[el-qurra-studio] remote: on, port %d", port());
	emit changed();
	return true;
}

bool RemoteServer::setEnabled(bool on)
{
	enabled = on;
	bool ok = true;
	if (!on)
		stop();
	else if (!active())
		ok = listen();
	enabled = on && ok;
	save();
	return ok;
}

void RemoteServer::stop()
{
	if (!active())
		return;
	server.close();
	for (QTcpSocket *s : clients.keys())
		s->abort();
	stateTimer.stop();
	levelTimer.stop();
	idleTimer.stop();
	blog(LOG_INFO, "[el-qurra-studio] remote: off");
	emit changed();
}

int RemoteServer::phones() const
{
	int n = 0;
	for (const Client &c : clients)
		n += c.stream;
	return n;
}

/* ---- sambungan ---- */

void RemoteServer::accept()
{
	while (QTcpSocket *socket = server.nextPendingConnection()) {
		connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
		if (clients.size() >= MAX_CLIENTS) {
			socket->abort();
			continue;
		}
		socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
		clients[socket].idle.start();
		connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
		connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
			for (Frame &f : frames)
				f.waiting.removeAll(socket);
			const bool phone = clients.take(socket).stream;
			if (!phone)
				return;
			if (!phones()) {
				stateTimer.stop();
				levelTimer.stop();
			}
			emit changed();
		});
	}
}

void RemoteServer::cleanIdle()
{
	for (QTcpSocket *s : clients.keys())
		if (!clients[s].stream && clients[s].idle.elapsed() > 30000)
			s->abort();
}

void RemoteServer::read(QTcpSocket *socket)
{
	while (clients.contains(socket)) {
		Client &c = clients[socket];
		if (c.stream) {
			socket->readAll();
			return;
		}
		c.in += socket->readAll();
		c.idle.restart();
		const int end = (int)c.in.indexOf("\r\n\r\n");
		if (end < 0 || c.in.size() > MAX_REQUEST) {
			if (c.in.size() > MAX_REQUEST)
				socket->abort();
			return;
		}
		const QList<QByteArray> lines = c.in.left(end).split('\n');
		const QList<QByteArray> first = lines[0].trimmed().split(' ');
		QByteArray sentKey;
		int length = 0;
		for (int i = 1; i < lines.size(); i++) {
			const int colon = (int)lines[i].indexOf(':');
			const QByteArray name = lines[i].left(colon).trimmed().toLower(), value = lines[i].mid(colon + 1).trimmed();
			if (name == "x-key")
				sentKey = value;
			else if (name == "content-length")
				length = value.toInt();
		}
		if (first.size() < 2 || length < 0 || length > MAX_REQUEST) {
			socket->abort();
			return;
		}
		if (c.in.size() < end + 4 + length)
			return; /* tunggu sisanya */
		const QByteArray body = c.in.mid(end + 4, length);
		c.in.remove(0, end + 4 + length);
		handle(socket, first[0], first[1].split('?')[0], sentKey, body);
	}
}

void RemoteServer::reply(QTcpSocket *socket, int code, const QByteArray &type, const QByteArray &body, const QByteArray &extra)
{
	const char *text = code == 200 ? "OK" : code == 401 ? "Unauthorized" : code == 429 ? "Too Many Requests" : "Not Found";
	QByteArray head = "HTTP/1.1 " + QByteArray::number(code) + " " + text + "\r\nContent-Type: " + type +
			  "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
			  "Referrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; connect-src 'self'; "
			  "img-src 'self' data: blob:; manifest-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'\r\n";
	if (type != "application/x-ndjson")
		head += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
	socket->write(head + extra + "\r\n" + body);
}

static QByteArray pageFile(const char *name)
{
	BPtr<char> path = obs_module_file(name);
	QFile file(QString::fromUtf8(path ? path.Get() : ""));
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void RemoteServer::handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &path, const QByteArray &sentKey,
			  const QByteArray &body)
{
	if (method == "GET" && path == "/") {
		QByteArray page = pageFile("remote/index.html");
		page.replace("%LANG%", QByteArray(obs_get_locale()).startsWith("id") ? "id" : "en");
		reply(socket, page.isEmpty() ? 404 : 200, "text/html; charset=utf-8", page);
		return;
	}
	if (method == "GET" && path == "/icon.png") {
		reply(socket, 200, "image/png", pageFile("remote/icon.png"));
		return;
	}
	if (method == "GET" && path == "/app.webmanifest") {
		reply(socket, 200, "application/manifest+json",
		      R"({"name":"El Qurra Studio","short_name":"El Qurra","start_url":"/","display":"standalone",)"
		      R"("background_color":"#0E1015","theme_color":"#0E1015","icons":[{"src":"/icon.png","sizes":"192x192","type":"image/png"}]})");
		return;
	}
	if (method == "POST" && path == "/pair") {
		pair(socket, body);
		return;
	}
	if (!same(sentKey, secret.toLatin1())) {
		reply(socket, 401, "application/json", "{}");
		return;
	}
	if (method == "GET" && path == "/live") {
		reply(socket, 200, "application/x-ndjson", {});
		clients[socket].stream = true;
		pushState(true);
		stateTimer.start();
		levelTimer.start();
		emit changed();
		return;
	}
	if (method == "GET" && path.startsWith("/frame/")) {
		askFrame(socket, path);
		return;
	}
	if (method == "POST" && path == "/do") {
		const QJsonObject command = QJsonDocument::fromJson(body).object();
		reply(socket, 200, "application/json", "{}");
		/* Dijalankan setelah jawaban terkirim: OBS bisa membuka kotak pesan di tengah perintah. */
		QTimer::singleShot(0, this, [this, command] {
			if (!active())
				return;
			act(command);
			poke();
		});
		return;
	}
	reply(socket, 404, "application/json", "{}");
}

/* ---- gambar tayangan ----
 * HP meminta satu gambar, menampilkannya, lalu meminta lagi: /frame/<gambar mana>/<nomor terakhir yang dipunya>.
 * Jadi jaringan yang lambat hanya mengurangi jumlah gambar, tidak membuatnya makin terlambat. */

void RemoteServer::askFrame(QTcpSocket *socket, const QByteArray &path)
{
	const QList<QByteArray> part = path.split('/');
	bool ok = false;
	const int view = part.size() == 4 ? part[2].toInt(&ok) : -1;
	if (!ok || view < 0 || view >= VIEWS || !wantFrame || !wantFrame(view)) {
		reply(socket, 404, "application/json", "{}");
		return;
	}
	Frame &f = frames[view];
	if (!f.jpeg.isEmpty() && f.number != part[3].toInt())
		sendFrame(socket, f);
	else if (!f.waiting.contains(socket))
		f.waiting << socket;
}

void RemoteServer::sendFrame(QTcpSocket *socket, const Frame &frame)
{
	reply(socket, 200, "image/jpeg", frame.jpeg, "X-Frame: " + QByteArray::number(frame.number) + "\r\n");
}

void RemoteServer::pushFrame(int view, const QByteArray &jpeg)
{
	Frame &f = frames[view];
	f.jpeg = jpeg;
	f.number++;
	const QList<QTcpSocket *> now = std::exchange(f.waiting, {});
	for (QTcpSocket *s : now)
		if (clients.contains(s))
			sendFrame(s, f);
}

/* Gambar lama dibuang supaya tidak terkirim sebagai gambar baru. Nomornya tetap berlanjut. */
void RemoteServer::clearFrame(int view)
{
	frames[view].jpeg.clear();
	for (QTcpSocket *s : std::exchange(frames[view].waiting, {}))
		if (clients.contains(s))
			reply(s, 404, "application/json", "{}");
}

/* Menukar PIN dengan kunci. Salah lima kali berarti dikunci satu menit untuk semua HP. */
void RemoteServer::pair(QTcpSocket *socket, const QByteArray &body)
{
	if (wrongPins >= PIN_TRIES) {
		if (lockedSince.elapsed() < PIN_LOCK_MS) {
			reply(socket, 429, "application/json", "{}");
			return;
		}
		wrongPins = 0;
	}
	const QString pin = QJsonDocument::fromJson(body).object().value("pin").toString();
	if (!same(pin.toUtf8(), pinCode.toUtf8())) {
		if (++wrongPins >= PIN_TRIES)
			lockedSince.start();
		reply(socket, 401, "application/json", "{}");
		return;
	}
	wrongPins = 0;
	reply(socket, 200, "application/json", "{\"key\":\"" + secret.toLatin1() + "\"}");
}

/* ---- kabar terbaru ---- */

void RemoteServer::broadcast(const QByteArray &line)
{
	lastSent.start();
	for (QTcpSocket *s : clients.keys()) {
		if (!clients.value(s).stream)
			continue;
		if (s->bytesToWrite() > MAX_BACKLOG)
			s->abort(); /* HP tidur atau hilang dari jaringan */
		else
			s->write(line + "\n");
	}
}

void RemoteServer::pushState(bool always)
{
	const QByteArray now = state();
	if (always || now != lastState)
		broadcast(lastState = now);
	else if (lastSent.elapsed() > 1500)
		broadcast("{}"); /* tanda masih tersambung */
}

void RemoteServer::poke()
{
	if (poked || !phones())
		return;
	poked = true;
	QTimer::singleShot(0, this, [this] {
		poked = false;
		if (phones())
			pushState();
	});
}
