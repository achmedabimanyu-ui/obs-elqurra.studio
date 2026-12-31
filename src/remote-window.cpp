#include "remote-window.hpp"
#include "knob.hpp"
#include "qr.hpp"
#include <obs-module.h>
#include <QHBoxLayout>
#include <QHash>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPainter>
#include <QVBoxLayout>
#include <algorithm>
#include <vector>
#ifdef _WIN32
#include <windows.h> /* paling akhir: makronya merusak nama di header lain */
/* Bagian depan IP_ADAPTER_ADDRESSES. Ditulis sendiri karena header aslinya butuh bagian SDK
 * yang tidak selalu terpasang; susunan ini tidak berubah sejak Windows XP. */
struct Adapter {
	ULONG length;
	DWORD index;
	Adapter *next;
	char *id;
	void *unicast, *anycast, *multicast, *dns;
	wchar_t *dnsSuffix, *description, *friendlyName;
};
extern "C" ULONG WINAPI GetAdaptersAddresses(ULONG family, ULONG flags, void *reserved, Adapter *list, ULONG *size);
#endif

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

/* ---- jaringan ---- */

struct Network {
	QString ip, label;
	int rank; /* kecil = paling mungkin dipakai HP */
};

/* Nama asli tiap adaptor. Qt hanya tahu "Ethernet 3", padahal itu bisa kabel USB dari HP. */
static QHash<int, QString> adapterNames()
{
	QHash<int, QString> names;
#ifdef _WIN32
	ULONG size = 32 * 1024;
	std::vector<unsigned char> buffer;
	ULONG result = ERROR_BUFFER_OVERFLOW;
	for (int i = 0; i < 3 && result == ERROR_BUFFER_OVERFLOW; i++) {
		buffer.resize(size);
		result = GetAdaptersAddresses(2 /* AF_INET */, 0, nullptr, reinterpret_cast<Adapter *>(buffer.data()), &size);
	}
	for (auto *a = result == NO_ERROR ? reinterpret_cast<Adapter *>(buffer.data()) : nullptr; a; a = a->next)
		names[(int)a->index] = QString::fromWCharArray(a->description);
#endif
	return names;
}

static QList<Network> networks()
{
	QList<Network> found;
	const QHash<int, QString> names = adapterNames();
	auto has = [](const QString &name, std::initializer_list<const char *> words) {
		return std::any_of(words.begin(), words.end(),
				   [&name](const char *w) { return name.contains(QLatin1String(w), Qt::CaseInsensitive); });
	};
	for (const QNetworkInterface &card : QNetworkInterface::allInterfaces()) {
		const auto flags = card.flags();
		if (!(flags & QNetworkInterface::IsRunning) || (flags & QNetworkInterface::IsLoopBack))
			continue;
		const QString name = names.value(card.index(), card.humanReadableName());
		const char *label = "Remote.NetOther";
		int rank = 5;
		if (has(name, {"Hyper-V", "VirtualBox", "VMware", "WSL", "TAP-", "WireGuard", "VPN", "Tailscale", "Bluetooth"})) {
			rank = 9;
		} else if (has(name, {"NDIS", "NCM", "Apple Mobile"})) {
			label = "Remote.NetUsb";
			rank = 0;
		} else if (has(name, {"Wi-Fi Direct"})) {
			label = "Remote.NetHotspot";
			rank = 1;
		} else if (card.type() == QNetworkInterface::Wifi) {
			label = "Remote.NetWifi";
			rank = 2;
		} else if (card.type() == QNetworkInterface::Ethernet) {
			label = "Remote.NetCable";
			rank = 3;
		}
		for (const QNetworkAddressEntry &entry : card.addressEntries()) {
			const QHostAddress ip = entry.ip();
			if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal())
				continue;
			found << Network{ip.toString(), rank == 9 ? name : T(label), rank};
		}
	}
	std::stable_sort(found.begin(), found.end(), [](const Network &a, const Network &b) { return a.rank < b.rank; });
	return found;
}

/* ---- gambar QR ---- */

class QrView : public QWidget {
public:
	QrView() { setFixedSize(216, 216); }
	void setText(const QString &value)
	{
		if (text == value)
			return;
		text = value;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white); /* selalu gelap di atas putih, supaya semua kamera HP bisa membacanya */
		p.drawRoundedRect(rect(), 12, 12);
		if (text.isEmpty())
			return;
		p.setRenderHint(QPainter::Antialiasing, false);
		p.setBrush(QColor("#10131A"));
		/* Ukuran kotak dibulatkan ke piksel layar supaya tidak ada garis putih di antaranya. */
		const double dpr = devicePixelRatioF();
		const double box = std::floor((width() - 28) * dpr / QrCode::SIZE) / dpr;
		const double from = std::round((width() - box * QrCode::SIZE) / 2 * dpr) / dpr;
		const QrCode code(text.toStdString());
		for (int y = 0; y < QrCode::SIZE; y++)
			for (int x = 0; x < QrCode::SIZE; x++)
				if (code.dark(x, y))
					p.drawRect(QRectF(from + x * box, from + y * box, box, box));
	}

private:
	QString text;
};

/* ---- jendela ---- */

RemoteWindow::RemoteWindow(QWidget *parent, RemoteServer &server_) : QDialog(parent), server(server_)
{
	setObjectName("ElQurraRemote");
	setWindowTitle("El Qurra Studio · " + T("Remote.Title"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

	auto text = [](const QString &value, const char *name) {
		auto *l = new QLabel(value);
		l->setObjectName(name);
		l->setWordWrap(true);
		return l;
	};

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(18, 16, 18, 16);
	outer->setSpacing(14);
	auto *top = new QHBoxLayout;
	auto *title = new QVBoxLayout;
	title->setSpacing(1);
	title->addWidget(text(T("Remote.Title"), "rwTitle"));
	status = text({}, "rwSub");
	title->addWidget(status);
	top->addLayout(title, 1);
	power = new Switch(QColor("#34D3B4"));
	power->setCheckable(true);
	power->setAccessibleName(T("Remote.Power"));
	power->setToolTip(T("Remote.Power"));
	top->addWidget(power);
	outer->addLayout(top);

	details = new QWidget;
	auto *columns = new QHBoxLayout(details);
	columns->setContentsMargins(0, 0, 0, 0);
	columns->setSpacing(18);
	qr = new QrView;
	qr->setAccessibleName(T("Remote.Qr"));
	columns->addWidget(qr, 0, Qt::AlignTop);
	auto *side = new QVBoxLayout;
	side->setSpacing(4);
	side->addWidget(text(T("Remote.Step1"), "rwStep"));
	side->addWidget(text(T("Remote.Step2"), "rwStep"));
	side->addSpacing(6);
	networkBox = new QComboBox;
	networkBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	networkBox->setMinimumContentsLength(8);
	networkBox->setAccessibleName(T("Remote.Network"));
	networkBox->setToolTip(T("Remote.NetworkTip"));
	side->addWidget(text(T("Remote.Network"), "rwSub"));
	side->addWidget(networkBox);
	side->addSpacing(6);
	side->addWidget(text(T("Remote.Manual"), "rwSub"));
	address = text({}, "rwBig");
	address->setTextInteractionFlags(Qt::TextSelectableByMouse);
	side->addWidget(address);
	auto *pinRow = new QHBoxLayout;
	pin = text({}, "rwBig");
	pin->setTextInteractionFlags(Qt::TextSelectableByMouse);
	pinRow->addWidget(pin, 1);
	renewButton = new QPushButton(T("Remote.Renew"));
	renewButton->setObjectName("rwButton");
	renewButton->setToolTip(T("Remote.RenewTip"));
	renewButton->setAutoDefault(false);
	renewButton->setCursor(Qt::PointingHandCursor);
	pinRow->addWidget(renewButton);
	side->addLayout(pinRow);
	side->addStretch(1);
	columns->addLayout(side, 1);
	outer->addWidget(details);
	outer->addWidget(text(T("Remote.Help"), "rwSub"));
	setFixedWidth(560);
	applyStyle();

	connect(power, &QAbstractButton::clicked, this, [this](bool on) {
		if (!server.setEnabled(on))
			QMessageBox::warning(this, T("Remote.Title"), T("Remote.NoPort"));
		showState();
	});
	connect(networkBox, &QComboBox::currentIndexChanged, this, [this] {
		if (filling)
			return;
		picked = true;
		showState();
	});
	connect(renewButton, &QPushButton::clicked, this, [this] {
		server.renew();
		showState();
	});
	connect(&server, &RemoteServer::changed, this, &RemoteWindow::showState);
	/* HP bisa dicolok atau WiFi berganti saat jendela ini terbuka. */
	ticker.setInterval(2000);
	connect(&ticker, &QTimer::timeout, this, [this] {
		fillNetworks();
		showState();
	});
}

void RemoteWindow::open()
{
	fillNetworks();
	showState();
	show();
	raise();
	activateWindow();
	ticker.start();
}

void RemoteWindow::hideEvent(QHideEvent *e)
{
	ticker.stop();
	QDialog::hideEvent(e);
}

void RemoteWindow::fillNetworks()
{
	const QList<Network> list = networks();
	QStringList now, before;
	for (const Network &n : list)
		now << n.label + " · " + n.ip;
	for (int i = 0; i < networkBox->count(); i++)
		before << networkBox->itemText(i);
	if (now == before)
		return;
	const QString last = networkBox->currentData().toString();
	filling = true;
	networkBox->clear();
	for (int i = 0; i < list.size(); i++)
		networkBox->addItem(now[i], list[i].ip);
	const int at = picked ? networkBox->findData(last) : 0;
	picked = picked && at >= 0;
	networkBox->setCurrentIndex(list.isEmpty() ? -1 : std::max(at, 0));
	filling = false;
}

void RemoteWindow::showState()
{
	const bool on = server.active();
	const QString ip = networkBox->currentData().toString();
	const bool ready = on && !ip.isEmpty();
	const QString place = QString("%1:%2").arg(ip).arg(server.port());
	power->setChecked(on);
	details->setEnabled(ready);
	details->setVisible(on);
	qr->setText(ready ? "http://" + place + "/#" + server.key() : QString());
	address->setText(ready ? place : "-");
	pin->setText("PIN " + server.pin().left(3) + " " + server.pin().mid(3));
	const int phones = server.phones();
	status->setText(!on ? T("Remote.Off")
			: ip.isEmpty() ? T("Remote.NoNetwork")
			: phones       ? T("Remote.Connected").arg(phones)
				       : T("Remote.Waiting"));
	layout()->activate();
	setFixedHeight(layout()->hasHeightForWidth() ? layout()->heightForWidth(width()) : sizeHint().height());
}

void RemoteWindow::applyStyle()
{
	const bool dark = parentWidget()->palette().color(QPalette::Window).lightness() < 128;
	QString qss = R"(
#ElQurraRemote { background: BACK; }
#rwTitle { font-size: 13pt; font-weight: 700; background: transparent; }
#rwSub { color: rgba(INK,0.62); background: transparent; }
#rwStep { background: transparent; }
#rwBig { font-size: 12pt; font-weight: 600; background: transparent; }
#ElQurraRemote QComboBox { min-height: 20px; padding: 3px 6px; margin: 0; border-radius: 6px; border: 1px solid rgba(INK,0.16); background: rgba(INK,0.06); }
#rwButton { min-height: 20px; padding: 3px 10px; margin: 0; border-radius: 6px; border: 1px solid rgba(INK,0.16); background: rgba(INK,0.06); }
#rwButton:hover { background: rgba(INK,0.13); }
#rwButton:focus { border-color: rgba(INK,0.75); }
)";
	qss.replace("BACK", dark ? "#1D1F26" : "#F2F3F6").replace("INK", dark ? "255,255,255" : "0,0,0");
	setStyleSheet(fontSizes(qss));
}
