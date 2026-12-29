#include "guide-audio.hpp"
#include <media-io/audio-io.h>
#include <util/platform.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

static constexpr uint64_t MS = 1000000ULL;
static constexpr uint64_t START_LEAD = 150 * MS;
/* Buffer audio OBS bisa tumbuh sampai ~960 ms, jadi ambil datanya lebih lambat dari itu. */
static constexpr uint64_t READ_DELAY = 1000 * MS;
static constexpr uint64_t RING_FRAMES = 1 << 18;

static uint64_t absDiff(uint64_t a, uint64_t b)
{
	return a > b ? a - b : b - a;
}

bool GuideAudio::open(const std::string &spec)
{
	close();

	struct obs_audio_info oai;
	if (!obs_get_audio_info(&oai))
		return false;
	rate = oai.samples_per_sec;
	channels = get_audio_channels(oai.speakers);
	ring.assign(channels, std::vector<float>(RING_FRAMES, 0.0f));

	struct audio_output_info info = {};
	info.name = "El Qurra Studio guide";
	info.samples_per_sec = rate;
	info.format = AUDIO_FORMAT_FLOAT_PLANAR;
	info.speakers = oai.speakers;
	info.input_callback = pull;
	info.input_param = this;
	if (audio_output_open(&out, &info) != AUDIO_OUTPUT_SUCCESS) {
		out = nullptr;
		return false;
	}

	if (spec.rfind("track:", 0) == 0) {
		mixIdx = std::clamp(atoi(spec.c_str() + 6), 1, 6) - 1;
		if (!audio_output_connect(obs_get_audio(), (size_t)mixIdx, nullptr, fromMixer, this)) {
			mixIdx = -1;
			close();
			return false;
		}
	} else {
		OBSSourceAutoRelease found = obs_get_source_by_uuid(spec.c_str());
		if (!found) {
			close();
			return false;
		}
		source = found.Get();
		obs_source_inc_active(source);
		obs_source_add_audio_capture_callback(source, fromSource, this);
	}
	return true;
}

void GuideAudio::close()
{
	if (mixIdx >= 0)
		audio_output_disconnect(obs_get_audio(), (size_t)mixIdx, fromMixer, this);
	if (source) {
		obs_source_remove_audio_capture_callback(source, fromSource, this);
		obs_source_dec_active(source);
		source = nullptr;
	}
	if (out)
		audio_output_close(out);
	out = nullptr;
	mixIdx = -1;
	gate = false;
	baseTs = blocks = readPos = writePos = 0;
	tsAdjustSet = false;
	ring.clear();
}

bool GuideAudio::pull(void *param, uint64_t, uint64_t end, uint64_t *newTs, uint32_t, struct audio_output_data *mixes)
{
	auto *self = static_cast<GuideAudio *>(param);
	if (!self->gate)
		return false;

	if (!self->baseTs) {
		/* Blok pertama: hening, menandai titik mulai bersama. */
		self->baseTs = end + START_LEAD;
		self->blocks = 1;
		*newTs = self->baseTs;
		std::lock_guard<std::mutex> lock(self->mutex);
		self->readPos = ns_to_audio_frames(self->rate, self->baseTs) + AUDIO_OUTPUT_FRAMES;
		return true;
	}

	const uint64_t ts = self->baseTs + audio_frames_to_ns(self->rate, self->blocks * AUDIO_OUTPUT_FRAMES);
	if (end < ts + audio_frames_to_ns(self->rate, AUDIO_OUTPUT_FRAMES) + READ_DELAY)
		return false;

	std::lock_guard<std::mutex> lock(self->mutex);
	for (size_t ch = 0; ch < self->channels; ch++) {
		float *dst = mixes[0].data[ch];
		if (!dst)
			continue;
		for (uint64_t i = 0; i < AUDIO_OUTPUT_FRAMES; i++) {
			float &sample = self->ring[ch][(self->readPos + i) % RING_FRAMES];
			dst[i] = sample;
			sample = 0.0f;
		}
	}
	self->readPos += AUDIO_OUTPUT_FRAMES;
	self->blocks++;
	*newTs = ts;
	return true;
}

void GuideAudio::write(const uint8_t *const *planes, uint32_t frames, uint64_t ts, bool muted)
{
	std::lock_guard<std::mutex> lock(mutex);
	if (!readPos)
		return;

	/* Sambung mulus kalau selisihnya cuma jitter; lompat kalau memang ada jeda. */
	uint64_t pos = ns_to_audio_frames(rate, ts);
	if (writePos && absDiff(pos, writePos) < rate * 70 / 1000)
		pos = writePos;
	writePos = pos + frames;
	if (muted)
		return;

	for (uint32_t i = 0; i < frames; i++) {
		const uint64_t p = pos + i;
		if (p < readPos || p >= readPos + RING_FRAMES)
			continue;
		for (size_t ch = 0; ch < channels; ch++) {
			if (planes[ch])
				ring[ch][p % RING_FRAMES] = reinterpret_cast<const float *>(planes[ch])[i];
		}
	}
}

void GuideAudio::fromMixer(void *param, size_t, struct audio_data *data)
{
	static_cast<GuideAudio *>(param)->write(data->data, data->frames, data->timestamp, false);
}

void GuideAudio::fromSource(void *param, obs_source_t *source, const struct audio_data *data, bool muted)
{
	auto *self = static_cast<GuideAudio *>(param);

	/* Sebagian perangkat memakai jam sendiri; geser ke jam sistem seperti OBS. */
	const uint64_t now = os_gettime_ns();
	if (absDiff(data->timestamp, now) < 2000 * MS) {
		self->tsAdjust = 0;
		self->tsAdjustSet = true;
	} else if (!self->tsAdjustSet || absDiff(data->timestamp + self->tsAdjust, now) > 2000 * MS) {
		self->tsAdjust = (int64_t)(now - data->timestamp);
		self->tsAdjustSet = true;
	}
	const uint64_t ts = data->timestamp + self->tsAdjust + obs_source_get_sync_offset(source);
	self->write(data->data, data->frames, ts, muted);
}
