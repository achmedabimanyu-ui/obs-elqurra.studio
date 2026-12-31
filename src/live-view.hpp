#pragma once
#include <obs.hpp>
#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <functional>
#include <mutex>

/* Gambar kecil untuk remot HP: yang sedang tayang, dan scene yang disiapkan di Mode Studio.
 * Hanya bekerja selama diminta. Kalau HP berhenti meminta, semuanya dilepas. */
class LiveView : public QObject {
	Q_OBJECT
public:
	enum { PROGRAM, NEXT, COUNT };

	explicit LiveView(QObject *parent = nullptr);
	~LiveView() override;

	std::function<void(int view, const QByteArray &jpeg)> ready; /* dipanggil di thread UI */
	std::function<void(int view)> ended;

	void want(int view);              /* HP meminta gambar; harus diulang supaya tetap jalan */
	void setNext(obs_source_t *scene); /* nullptr kalau Mode Studio mati */
	void stop();

private:
	struct Feed {
		std::atomic<bool> on{false};
		std::atomic<bool> encoding{false};
		uint64_t gapNs = 0;
		QElapsedTimer asked; /* thread UI */
		/* Selebihnya milik thread gambar OBS */
		gs_texrender_t *small = nullptr;
		gs_stagesurf_t *stage = nullptr;
		uint64_t stagedAt = 0, nextAt = 0;
		uint32_t cx = 0, cy = 0;
	};
	static void rendered(void *param);
	void draw(int view, const struct obs_video_info &ovi, uint64_t now);
	void fetch(int view);
	void checkIdle();
	void release();

	Feed feeds[COUNT];
	std::mutex nextLock;
	OBSWeakSource next;
	uint64_t slowUntil = 0; /* thread gambar OBS */
	uint32_t lagged = 0;
	QThreadPool pool;
	QTimer idle;
	bool attached = false;
};
