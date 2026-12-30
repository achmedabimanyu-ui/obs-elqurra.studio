#pragma once
#include "config-manager.hpp"
#include "talk-switch.hpp"
#include <obs-frontend-api.h>
#include <QObject>
#include <QTimer>

/* Ganti scene program otomatis mengikuti orang yang sedang bicara. */
class AutoSwitch : public QObject {
	Q_OBJECT
public:
	explicit AutoSwitch(QObject *parent = nullptr);

	/* Pembicara yang punya mic dan scene. Kosong = belum bisa dipakai. */
	static QList<TalkerCfg> ready(const TalkCfg &cfg);
	static float level(const TalkerCfg &t);
	/* Pasang filter pembaca suara dan mode dua mic sesuai pilihan. */
	static void prepare(const TalkCfg &cfg);

	bool start(const TalkCfg &cfg);
	void stop();
	bool active() const { return timer.isActive(); }
	void sceneChanged(); /* dipanggil saat scene program berganti */

signals:
	void changed();
	void takenOver(); /* pengguna memilih scene sendiri */

private:
	void tick();
	QString sceneOf(int shot) const;

	QTimer timer;
	TalkSwitch logic;
	QList<TalkerCfg> talkers;
	QString wide;
	QString expected; /* scene yang terakhir dipasang di sini */
};
