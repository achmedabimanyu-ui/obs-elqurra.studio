#pragma once
#include <obs.hpp>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

/* Audio panduan yang sama untuk semua rekaman ISO, sekaligus "gerbang mulai".
 *
 * Encoder video OBS menunggu paket audio pertama, lalu mulai di frame pertama
 * yang waktunya >= waktu audio itu. Semua ISO memakai audio_t ini, jadi dengan
 * menahan audio sampai semua output siap lalu mengirim blok pertama bertanda
 * waktu sedikit di depan, semua file mulai di frame yang sama persis. */
class GuideAudio {
public:
	~GuideAudio() { close(); }

	/* spec: "track:1".."track:6" (mixer OBS) atau UUID sebuah source audio */
	bool open(const std::string &spec);
	void openGate() { gate = true; }
	void close();
	audio_t *audio() const { return out; }

private:
	static bool pull(void *param, uint64_t start, uint64_t end, uint64_t *newTs, uint32_t mixers,
			 struct audio_output_data *mixes);
	static void fromMixer(void *param, size_t mixIdx, struct audio_data *data);
	static void fromSource(void *param, obs_source_t *source, const struct audio_data *data, bool muted);
	void write(const uint8_t *const *planes, uint32_t frames, uint64_t ts, bool muted);

	audio_t *out = nullptr;
	OBSSource source;
	int mixIdx = -1;
	uint32_t rate = 48000;
	size_t channels = 2;

	std::atomic<bool> gate{false};
	uint64_t baseTs = 0;
	uint64_t blocks = 0;

	std::mutex mutex;
	std::vector<std::vector<float>> ring;
	uint64_t readPos = 0; /* 0 = belum mulai */
	uint64_t writePos = 0;
	int64_t tsAdjust = 0;
	bool tsAdjustSet = false;
};
