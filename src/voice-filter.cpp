#include "voice-filter.hpp"
#include "preset-store.hpp"
#include <media-io/audio-io.h>
#include <obs-module.h>
#include <util/platform.h>
#include <atomic>
#include <cstring>
#include <mutex>

static const char *FILTER_ID = "el_qurra_voice";
static const char *DENOISE_ID = "noise_suppress_filter_v2";
static const char *DENOISE_NAME = "El Qurra Peredam Bising";

namespace {
struct VoiceFilter {
	obs_source_t *context = nullptr;
	std::mutex mutex;
	VoiceFx fx;
	size_t channels = 2;
	VoiceParams params;
	bool dual = false;
	bool bypass = false;
	std::atomic<float> level[2] = {-120.0f, -120.0f};
	std::atomic<float> out{-120.0f};
	std::atomic<uint64_t> heardAt{0};
};
}

static std::function<void(obs_source_t *)> openStudio;

static VoiceParams paramsFrom(obs_data_t *s)
{
	const VoicePreset *base = builtinPreset(obs_data_get_string(s, "preset"));
	VoiceParams p = base ? base->p : VoiceParams();
	/* Versi 1.4.0 hanya menyimpan pengali gema. */
	if (obs_data_has_user_value(s, "echo"))
		p.wet = std::min(100.0f, p.wet * (float)obs_data_get_double(s, "echo") / 100.0f);
	PresetStore::read(s, p);
	return p;
}

/* Panggil dengan mutex terkunci. */
static void configure(VoiceFilter *f)
{
	const uint32_t rate = audio_output_get_sample_rate(obs_get_audio());
	f->channels = audio_output_get_channels(obs_get_audio());
	f->fx.configure(f->bypass ? VoiceParams() : f->params, (float)(rate ? rate : 48000), f->dual);
}

static void filterUpdate(void *data, obs_data_t *s)
{
	auto *f = static_cast<VoiceFilter *>(data);
	std::lock_guard<std::mutex> lock(f->mutex);
	f->params = paramsFrom(s);
	f->dual = obs_data_get_bool(s, "dual");
	configure(f);
}

static void *filterCreate(obs_data_t *settings, obs_source_t *context)
{
	auto *f = new VoiceFilter;
	f->context = context;
	filterUpdate(f, settings);
	return f;
}

static struct obs_audio_data *filterAudio(void *data, struct obs_audio_data *audio)
{
	auto *f = static_cast<VoiceFilter *>(data);
	auto *left = reinterpret_cast<float *>(audio->data[0]);
	if (!left)
		return audio;
	auto *right = f->channels > 1 ? reinterpret_cast<float *>(audio->data[1]) : nullptr;
	std::lock_guard<std::mutex> lock(f->mutex);
	f->fx.process(left, right, audio->frames);
	f->level[0] = f->fx.meterDb(0);
	f->level[1] = right ? f->fx.meterDb(1) : f->fx.meterDb(0);
	f->out = f->fx.outDb();
	f->heardAt = os_gettime_ns();
	return audio;
}

static obs_properties_t *filterProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_button(props, "studio", obs_module_text("Studio.Open"),
				  [](obs_properties_t *, obs_property_t *, void *data) {
					  if (data && openStudio)
						  openStudio(obs_filter_get_parent(static_cast<VoiceFilter *>(data)->context));
					  return false;
				  });
	obs_properties_add_bool(props, "dual", obs_module_text("Voice.Dual"));
	return props;
}

void registerVoiceFilter(std::function<void(obs_source_t *)> open)
{
	openStudio = std::move(open);
	static struct obs_source_info info = {};
	info.id = FILTER_ID;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return obs_module_text("Voice.Filter"); };
	info.create = filterCreate;
	info.destroy = [](void *data) { delete static_cast<VoiceFilter *>(data); };
	info.update = filterUpdate;
	info.filter_audio = filterAudio;
	info.get_properties = filterProperties;
	obs_register_source(&info);
}

/* ---- dipakai panel ---- */

static OBSSourceAutoRelease find(obs_source_t *source)
{
	struct Search {
		obs_source_t *found;
	} search = {nullptr};
	if (source)
		obs_source_enum_filters(
			source,
			[](obs_source_t *, obs_source_t *filter, void *param) {
				auto *s = static_cast<Search *>(param);
				if (!s->found && strcmp(obs_source_get_unversioned_id(filter), FILTER_ID) == 0)
					s->found = obs_source_get_ref(filter);
			},
			&search);
	return OBSSourceAutoRelease(search.found);
}

static OBSSourceAutoRelease findOrAdd(obs_source_t *source)
{
	OBSSourceAutoRelease filter = find(source);
	if (!filter && source) {
		filter = obs_source_create(FILTER_ID, obs_module_text("Voice.Filter"), nullptr, nullptr);
		if (filter)
			obs_source_filter_add(source, filter);
	}
	return filter;
}

static VoiceFilter *dataOf(obs_source_t *filter)
{
	return filter ? static_cast<VoiceFilter *>(obs_obj_get_data(filter)) : nullptr;
}

Voice::State Voice::state(obs_source_t *source)
{
	State st;
	OBSSourceAutoRelease filter = find(source);
	if (!filter || !obs_source_enabled(filter))
		return st;
	OBSDataAutoRelease s = obs_source_get_settings(filter);
	const QString id = QString::fromUtf8(obs_data_get_string(s, "preset"));
	if (!id.isEmpty())
		st.preset = id;
	st.params = paramsFrom(s);
	return st;
}

void Voice::apply(obs_source_t *source, const State &st)
{
	if (!source)
		return;
	OBSSourceAutoRelease filter = findOrAdd(source);
	if (!filter)
		return;
	OBSDataAutoRelease s = obs_data_create();
	obs_data_set_string(s, "preset", st.preset.toUtf8().constData());
	PresetStore::write(s, st.params);
	obs_source_update(filter, s);
	if (!obs_source_enabled(filter))
		obs_source_set_enabled(filter, true);
	const bool wantDenoise = st.params.cleanOn && st.params.denoise;

	/* Peredam bising bawaan OBS, hanya untuk bicara. RNNoise bisa memotong bacaan yang panjang dan lembut. */
	OBSSourceAutoRelease denoise = obs_source_get_filter_by_name(source, DENOISE_NAME);
	if (wantDenoise && !denoise) {
		OBSDataAutoRelease ds = obs_data_create();
		obs_data_set_string(ds, "method", "rnnoise");
		denoise = obs_source_create(DENOISE_ID, DENOISE_NAME, ds, nullptr);
		if (denoise) {
			obs_source_filter_add(source, denoise);
			obs_source_filter_set_order(source, denoise, OBS_ORDER_MOVE_TOP); /* diproses paling dulu */
		}
	} else if (!wantDenoise && denoise) {
		obs_source_filter_remove(source, denoise);
	}
}

bool Voice::dual(obs_source_t *source)
{
	OBSSourceAutoRelease filter = find(source);
	if (!filter)
		return false;
	OBSDataAutoRelease s = obs_source_get_settings(filter);
	return obs_data_get_bool(s, "dual");
}

void Voice::setDual(obs_source_t *source, bool on)
{
	if (!source || dual(source) == on)
		return;
	OBSSourceAutoRelease filter = findOrAdd(source);
	if (!filter)
		return;
	OBSDataAutoRelease s = obs_data_create();
	obs_data_set_bool(s, "dual", on);
	obs_source_update(filter, s);
}

void Voice::ensure(obs_source_t *source)
{
	OBSSourceAutoRelease filter = findOrAdd(source);
	if (filter && !obs_source_enabled(filter))
		obs_source_set_enabled(filter, true);
}

float Voice::level(obs_source_t *source, int side)
{
	OBSSourceAutoRelease filter = find(source);
	auto *f = dataOf(filter);
	/* Mic dimatikan, dicabut, atau tidak mengirim data: anggap diam. */
	if (!f || obs_source_muted(source) || os_gettime_ns() - f->heardAt > 300000000ULL)
		return -120.0f;
	const float l = f->level[0], r = f->level[1];
	return side == 1 ? l : side == 2 ? r : std::max(l, r);
}

float Voice::outLevel(obs_source_t *source)
{
	OBSSourceAutoRelease filter = find(source);
	auto *f = dataOf(filter);
	return !f || obs_source_muted(source) || os_gettime_ns() - f->heardAt > 300000000ULL ? -120.0f : f->out.load();
}

void Voice::setBypass(obs_source_t *source, bool on)
{
	OBSSourceAutoRelease filter = find(source);
	auto *f = dataOf(filter);
	if (!f)
		return;
	std::lock_guard<std::mutex> lock(f->mutex);
	if (f->bypass == on)
		return;
	f->bypass = on;
	configure(f);
}
