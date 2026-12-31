#include "live-view.hpp"
#include <graphics/matrix4.h>
#include <graphics/vec4.h>
#include <QBuffer>
#include <QImageWriter>
#include <algorithm>
#include <cstring>

static constexpr uint32_t LONG_SIDE = 640;
static constexpr int QUALITY = 70;
static constexpr int IDLE_MS = 4500; /* lebih lama dari batas tunggu HP (4 detik), supaya yang masih menunggu tidak diputus */
static constexpr uint64_t SLOW_GAP_NS = 995000000, SLOW_FOR_NS = 5000000000;

LiveView::LiveView(QObject *parent) : QObject(parent)
{
	feeds[PROGRAM].gapNs = 95000000;  /* 10 gambar per detik, sedikit di bawah 100 ms supaya tidak meleset satu frame */
	feeds[NEXT].gapNs = 195000000; /* 5, karena scene ini harus digambar lagi khusus untuk HP */
	pool.setMaxThreadCount(1);
	pool.setThreadPriority(QThread::LowPriority); /* rekaman selalu didahulukan */
	idle.setInterval(500);
	connect(&idle, &QTimer::timeout, this, &LiveView::checkIdle);
}

LiveView::~LiveView()
{
	ended = nullptr;
	stop();
}

void LiveView::want(int view)
{
	Feed &f = feeds[view];
	f.asked.start();
	f.on = true;
	if (attached)
		return;
	attached = true;
	lagged = obs_get_lagged_frames();
	slowUntil = 0;
	obs_add_main_rendered_callback(rendered, this);
	idle.start();
}

void LiveView::setNext(obs_source_t *scene)
{
	std::lock_guard<std::mutex> lock(nextLock);
	next = OBSGetWeakRef(scene);
}

void LiveView::checkIdle()
{
	bool any = false;
	for (int i = 0; i < COUNT; i++) {
		Feed &f = feeds[i];
		if (f.on && f.asked.elapsed() > IDLE_MS) {
			f.on = false;
			if (ended)
				ended(i);
		}
		any |= f.on;
	}
	if (!any)
		stop();
}

void LiveView::stop()
{
	idle.stop();
	if (!attached)
		return;
	attached = false;
	for (Feed &f : feeds)
		f.on = false;
	obs_remove_main_rendered_callback(rendered, this);
	release();
	pool.waitForDone();
}

void LiveView::release()
{
	obs_enter_graphics();
	for (Feed &f : feeds) {
		gs_texrender_destroy(f.small);
		gs_stagesurface_destroy(f.stage);
		f.small = nullptr;
		f.stage = nullptr;
		f.stagedAt = f.nextAt = 0;
	}
	obs_leave_graphics();
}

/* ---- di thread gambar OBS, sekali untuk tiap frame ---- */

void LiveView::rendered(void *param)
{
	auto *self = static_cast<LiveView *>(param);
	const uint64_t now = obs_get_video_frame_time();
	obs_video_info ovi;
	if (!obs_get_main_texture() || !obs_get_video_info(&ovi) || !ovi.base_width || !ovi.base_height)
		return;
	/* OBS mulai kehilangan gambar: HP cukup satu gambar per detik dulu, supaya rekaman tidak terganggu. */
	if (const uint32_t lagged = obs_get_lagged_frames(); lagged != self->lagged) {
		self->lagged = lagged;
		self->slowUntil = now + SLOW_FOR_NS;
	}
	for (int i = 0; i < COUNT; i++) {
		Feed &f = self->feeds[i];
		/* Diambil satu frame setelah disalin, supaya OBS tidak menunggu kartu grafis. */
		if (f.stagedAt && f.stagedAt != now)
			self->fetch(i);
		if (f.on && !f.stagedAt && !f.encoding && now >= f.nextAt)
			self->draw(i, ovi, now);
	}
}

void LiveView::draw(int view, const obs_video_info &ovi, uint64_t now)
{
	Feed &f = feeds[view];
	OBSSourceAutoRelease scene;
	if (view == NEXT) {
		std::lock_guard<std::mutex> lock(nextLock);
		scene = OBSGetStrongRef(next);
		if (!scene)
			return;
	}
	const uint32_t longest = std::max(ovi.base_width, ovi.base_height), side = std::min(longest, LONG_SIDE);
	const uint32_t cx = std::max(2u, ovi.base_width * side / longest), cy = std::max(2u, ovi.base_height * side / longest);
	if (!f.small)
		f.small = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	if (!f.stage || f.cx != cx || f.cy != cy) {
		gs_stagesurface_destroy(f.stage);
		f.stage = gs_stagesurface_create(cx, cy, GS_BGRA);
		f.cx = cx;
		f.cy = cy;
	}
	f.nextAt = now + (now < slowUntil ? SLOW_GAP_NS : f.gapNs);
	gs_texrender_reset(f.small);
	if (!f.stage || !gs_texrender_begin_with_color_space(f.small, cx, cy, GS_CS_SRGB))
		return;
	vec4 black;
	vec4_set(&black, 0, 0, 0, 1);
	gs_clear(GS_CLEAR_COLOR, &black, 0, 0);
	if (scene) {
		gs_ortho(0, (float)ovi.base_width, 0, (float)ovi.base_height, -100, 100);
		obs_source_video_render(scene);
	} else {
		gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
		gs_texture_t *tex = obs_get_main_texture();
		gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_BILINEAR_LOWRES); /* halus walau dikecilkan jauh */
		gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), tex);
		gs_blend_state_push();
		gs_enable_blending(false);
		while (gs_effect_loop(effect, "Draw"))
			gs_draw_sprite(tex, 0, cx, cy);
		gs_blend_state_pop();
	}
	gs_texrender_end(f.small);
	gs_stage_texture(f.stage, gs_texrender_get_texture(f.small));
	f.stagedAt = now;
}

void LiveView::fetch(int view)
{
	Feed &f = feeds[view];
	f.stagedAt = 0;
	uint8_t *data = nullptr;
	uint32_t line = 0;
	if (!gs_stagesurface_map(f.stage, &data, &line))
		return;
	QImage image((int)f.cx, (int)f.cy, QImage::Format_RGB32);
	for (uint32_t y = 0; y < f.cy && !image.isNull(); y++)
		memcpy(image.scanLine((int)y), data + (size_t)y * line, (size_t)f.cx * 4);
	gs_stagesurface_unmap(f.stage);
	if (image.isNull())
		return;
	f.encoding = true;
	pool.start([this, view, image = std::move(image)] {
		QByteArray jpeg;
		QBuffer buffer(&jpeg);
		buffer.open(QIODevice::WriteOnly);
		QImageWriter writer(&buffer, "jpeg");
		writer.setQuality(QUALITY);
		const bool ok = writer.write(image);
		feeds[view].encoding = false;
		if (ok)
			QMetaObject::invokeMethod(this, [this, view, jpeg] {
				if (feeds[view].on && ready)
					ready(view, jpeg);
			}, Qt::QueuedConnection);
	});
}
