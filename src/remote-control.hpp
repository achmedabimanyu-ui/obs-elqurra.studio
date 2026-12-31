#pragma once
#include "live-view.hpp"
#include "remote-server.hpp"
#include "voice-filter.hpp"
#include <obs.hpp>
#include <QMap>
#include <atomic>
#include <memory>

/* Remot HP: menerjemahkan keadaan OBS jadi JSON dan perintah dari HP jadi aksi.
 * Bagian milik panel (layar, rekaman kamera, scene otomatis) diisi lewat addPanel dan doPanel. */
class RemoteControl : public QObject {
	Q_OBJECT
public:
	explicit RemoteControl(QObject *parent = nullptr);
	~RemoteControl() override;

	std::function<void(QJsonObject &)> addPanel;
	std::function<void(const QJsonObject &)> doPanel;
	std::function<void()> soundChanged; /* preset atau volume diubah dari HP */

	RemoteServer server;

private:
	struct Meter {
		explicit Meter(obs_source_t *source);
		~Meter();
		obs_volmeter_t *volmeter;
		std::atomic<float> db{-120.0f};
	};
	QByteArray state();
	QByteArray levels();
	void act(const QJsonObject &command);
	void sound(const QString &action, const QJsonObject &command);

	LiveView view;
	QMap<QString, std::shared_ptr<Meter>> meters; /* UUID mic -> pengukur, ada hanya saat HP tersambung */
	QStringList order;                            /* urutan mic yang dikirim ke HP */
};
