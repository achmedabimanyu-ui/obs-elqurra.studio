#include "auto-switch.hpp"
#include "voice-filter.hpp"
#include <util/platform.h>
#include <QMap>

static int64_t nowMs()
{
	return (int64_t)(os_gettime_ns() / 1000000ULL);
}

static QString programScene()
{
	OBSSourceAutoRelease s = obs_frontend_get_current_scene();
	return s ? QString::fromUtf8(obs_source_get_uuid(s)) : QString();
}

AutoSwitch::AutoSwitch(QObject *parent) : QObject(parent)
{
	timer.setInterval(50);
	connect(&timer, &QTimer::timeout, this, &AutoSwitch::tick);
}

QList<TalkerCfg> AutoSwitch::ready(const TalkCfg &cfg)
{
	QList<TalkerCfg> list;
	for (const TalkerCfg &t : cfg.talkers)
		if (!t.mic.isEmpty() && !t.scene.isEmpty())
			list << t;
	return list;
}

float AutoSwitch::level(const TalkerCfg &t)
{
	OBSSourceAutoRelease s = obs_get_source_by_uuid(t.mic.toUtf8().constData());
	return s ? Voice::level(s, t.side) : -120.0f;
}

void AutoSwitch::prepare(const TalkCfg &cfg)
{
	QMap<QString, bool> dual;
	for (const TalkerCfg &t : cfg.talkers)
		if (!t.mic.isEmpty())
			dual[t.mic] = dual.value(t.mic) || t.side;
	for (auto it = dual.begin(); it != dual.end(); ++it) {
		OBSSourceAutoRelease s = obs_get_source_by_uuid(it.key().toUtf8().constData());
		Voice::ensure(s);
		Voice::setDual(s, it.value());
	}
}

bool AutoSwitch::start(const TalkCfg &cfg)
{
	talkers = ready(cfg);
	wide = cfg.wideScene;
	if (talkers.isEmpty() || (talkers.size() < 2 && wide.isEmpty()))
		return false;
	prepare(cfg);
	logic.holdMs = cfg.holdMs;
	logic.minShotMs = cfg.minShotMs;
	logic.hasWide = !wide.isEmpty();
	expected = programScene();
	int shown = -2; /* scene sekarang bukan milik siapa pun */
	for (int i = 0; i < talkers.size(); i++)
		if (talkers[i].scene == expected)
			shown = i;
	if (!wide.isEmpty() && (shown == -2 || expected == wide))
		shown = TalkSwitch::WIDE;
	logic.reset((int)talkers.size(), nowMs(), shown);
	timer.start();
	emit changed();
	return true;
}

void AutoSwitch::stop()
{
	if (!timer.isActive())
		return;
	timer.stop();
	emit changed();
}

QString AutoSwitch::sceneOf(int shot) const
{
	return shot == TalkSwitch::WIDE ? wide : shot >= 0 && shot < talkers.size() ? talkers[shot].scene : QString();
}

void AutoSwitch::tick()
{
	std::vector<float> db;
	for (const TalkerCfg &t : talkers)
		db.push_back(level(t));
	const QString scene = sceneOf(logic.update(db, nowMs()));
	if (scene.isEmpty() || scene == expected)
		return;
	OBSSourceAutoRelease s = obs_get_source_by_uuid(scene.toUtf8().constData());
	if (!s)
		return;
	expected = scene;
	obs_frontend_set_current_scene(s);
	emit changed();
}

void AutoSwitch::sceneChanged()
{
	if (!timer.isActive() || programScene() == expected)
		return;
	stop();
	emit takenOver();
}
