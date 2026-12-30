#pragma once
/* Pengolah suara: potong dengung, de-esser, EQ, perata volume, kompresor, ampli, gema ruang, limiter.
 * C++ murni tanpa OBS dan Qt, jadi bisa diuji di luar OBS. */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

/* Semua yang bisa diatur. Sakelar disimpan sebagai 0 atau 1 supaya satu tabel cukup untuk semuanya. */
struct VoiceParams {
	float cleanOn = 0, lowcut = 80, deess = 5, denoise = 0;
	float toneOn = 0, bass = 0, mud = 0, presence = 0, air = 0;
	float ampOn = 0, gain = 0, drive = 25, model = 0, blend = 100;
	float compOn = 0, ratio = 2, threshold = -22, level = 9, attack = 20, release = 250;
	float roomOn = 0, wet = 20, decay = 1.3f, size = 62, predelay = 18, bright = 7000;
	float width = 100, volume = 0;
};

struct VoiceParam {
	const char *key;
	float VoiceParams::*field;
	float min, max;
	char unit; /* 'b' sakelar, 'n' pilihan, 'd' dB, '%', 'h' Hz, 's' detik, 'm' ms, ':' rasio */
};

inline const std::vector<VoiceParam> &voiceParams()
{
	using P = VoiceParams;
	static const std::vector<VoiceParam> list = {
		{"clean_on", &P::cleanOn, 0, 1, 'b'}, {"lowcut", &P::lowcut, 30, 250, 'h'},
		{"deess", &P::deess, 0, 12, 'd'},     {"denoise", &P::denoise, 0, 1, 'b'},
		{"tone_on", &P::toneOn, 0, 1, 'b'},   {"bass", &P::bass, -9, 9, 'd'},
		{"mud", &P::mud, -9, 9, 'd'},         {"presence", &P::presence, -9, 9, 'd'},
		{"air", &P::air, -9, 9, 'd'},         {"amp_on", &P::ampOn, 0, 1, 'b'},
		{"gain", &P::gain, -12, 24, 'd'},     {"drive", &P::drive, 0, 100, '%'},
		{"model", &P::model, 0, 2, 'n'},      {"blend", &P::blend, 0, 100, '%'},
		{"comp_on", &P::compOn, 0, 1, 'b'},   {"ratio", &P::ratio, 1, 8, ':'},
		{"threshold", &P::threshold, -40, -6, 'd'}, {"level", &P::level, 0, 15, 'd'},
		{"attack", &P::attack, 1, 100, 'm'},  {"release", &P::release, 30, 800, 'm'},
		{"room_on", &P::roomOn, 0, 1, 'b'},   {"wet", &P::wet, 0, 100, '%'},
		{"decay", &P::decay, 0.3f, 6, 's'},   {"size", &P::size, 30, 160, '%'},
		{"predelay", &P::predelay, 0, 120, 'm'}, {"bright", &P::bright, 1500, 12000, 'h'},
		{"width", &P::width, 0, 150, '%'},    {"volume", &P::volume, -12, 12, 'd'},
	};
	return list;
}

inline bool sameParams(const VoiceParams &a, const VoiceParams &b)
{
	for (const VoiceParam &p : voiceParams())
		if (std::fabs(a.*p.field - b.*p.field) > 0.002f * (p.max - p.min))
			return false;
	return true;
}

struct VoicePreset {
	const char *id;
	const char *name; /* kunci terjemahan */
	VoiceParams p;
};

/* Gema sengaja menyebar halus (difus). Echo yang memantul jelas akan mengulang bunyi huruf,
 * dan itu tidak pantas untuk bacaan Al-Qur'an. */
inline const std::vector<VoicePreset> &voicePresets()
{
	static const std::vector<VoicePreset> list = [] {
		std::vector<VoicePreset> v;
		v.push_back({"none", "Voice.None", VoiceParams()});
		VoiceParams p;
		p.cleanOn = p.toneOn = p.ampOn = p.compOn = p.denoise = 1;
		p.lowcut = 80; p.deess = 6;
		p.bass = 1.5f; p.mud = -2.5f; p.presence = 2.5f; p.air = 1.5f;
		p.drive = 12; p.model = 0;
		p.ratio = 3; p.threshold = -24; p.level = 15; p.attack = 8; p.release = 140;
		v.push_back({"podcast", "Voice.Podcast", p});

		p = VoiceParams();
		p.cleanOn = p.toneOn = p.compOn = p.roomOn = 1;
		p.lowcut = 75;
		p.bass = 1; p.mud = -1.5f; p.presence = 1.5f; p.air = 1.5f;
		p.wet = 18; p.decay = 1.3f; p.size = 62; p.predelay = 18; p.bright = 7000;
		v.push_back({"murottal", "Voice.Murottal", p});

		p.lowcut = 90;
		p.bass = 0; p.mud = -2; p.presence = 2; p.air = 1.5f;
		p.ratio = 2.2f; p.attack = 15; p.release = 220;
		p.wet = 32; p.decay = 3.6f; p.size = 125; p.predelay = 42; p.bright = 5200;
		v.push_back({"haram", "Voice.Haram", p});

		p.lowcut = 80;
		p.bass = 1.5f; p.mud = -1.5f; p.presence = 1; p.air = -1;
		p.ratio = 2; p.attack = 20; p.release = 250;
		p.wet = 27; p.decay = 2.3f; p.size = 90; p.predelay = 28; p.bright = 3600;
		v.push_back({"nabawi", "Voice.Nabawi", p});
		return v;
	}();
	return list;
}

inline const VoicePreset *builtinPreset(const std::string &id)
{
	for (const VoicePreset &p : voicePresets())
		if (id == p.id)
			return &p;
	return nullptr;
}

namespace fx {
constexpr float PI = 3.14159265358979f;
inline float toDb(float ms) { return 10.0f * std::log10(ms + 1e-12f); }
inline float toGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float smooth(float seconds, float rate) { return 1.0f - std::exp(-1.0f / (std::max(seconds, 1e-5f) * rate)); }

struct Biquad {
	float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	float run(float x)
	{
		const float y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return y;
	}
	/* Rumus Audio EQ Cookbook (Robert Bristow-Johnson) */
	void set(char type, float hz, float q, float db, float rate)
	{
		const float w = 2 * PI * std::min(hz, rate * 0.45f) / rate, c = std::cos(w), s = std::sin(w);
		const float al = s / (2 * q), A = std::pow(10.0f, db / 40.0f), r = 2 * std::sqrt(A) * al;
		float n0 = 1, n1 = 0, n2 = 0, d0 = 1, d1 = 0, d2 = 0;
		switch (type) {
		case 'H': n0 = (1 + c) / 2; n1 = -(1 + c); n2 = n0; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
		case 'L': n0 = (1 - c) / 2; n1 = 1 - c; n2 = n0; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
		case 'p': n0 = 1 + al * A; n1 = -2 * c; n2 = 1 - al * A; d0 = 1 + al / A; d1 = -2 * c; d2 = 1 - al / A; break;
		case 'l':
			n0 = A * ((A + 1) - (A - 1) * c + r); n1 = 2 * A * ((A - 1) - (A + 1) * c);
			n2 = A * ((A + 1) - (A - 1) * c - r); d0 = (A + 1) + (A - 1) * c + r;
			d1 = -2 * ((A - 1) + (A + 1) * c); d2 = (A + 1) + (A - 1) * c - r;
			break;
		case 'h':
			n0 = A * ((A + 1) + (A - 1) * c + r); n1 = -2 * A * ((A - 1) + (A + 1) * c);
			n2 = A * ((A + 1) + (A - 1) * c - r); d0 = (A + 1) - (A - 1) * c + r;
			d1 = 2 * ((A - 1) - (A + 1) * c); d2 = (A + 1) - (A - 1) * c - r;
			break;
		default: break;
		}
		b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
	}
};

struct Delay {
	std::vector<float> buf;
	size_t at = 0;
	void resize(size_t n) { buf.assign(std::max<size_t>(n, 1), 0.0f); at = 0; }
	float read() const { return buf[at]; }
	void write(float v) { buf[at] = v; at = at + 1 == buf.size() ? 0 : at + 1; }
	float allpass(float x, float g)
	{
		const float d = read(), v = x - g * d;
		write(v);
		return d + g * v;
	}
};

/* Gema ruang: diffuser allpass, lalu 8 jalur tunda yang saling bercampur (feedback delay network). */
class Reverb {
public:
	/* Ukuran ruang dan jeda mengubah panjang buffer, jadi gemanya mulai dari kosong lagi. */
	void resize(const VoiceParams &p, float rate)
	{
		static const float diffMs[2][4] = {{4.77f, 7.31f, 12.73f, 19.31f}, {5.03f, 7.93f, 11.87f, 20.23f}};
		static const float lineMs[8] = {41.3f, 47.9f, 55.1f, 61.7f, 68.9f, 76.3f, 83.9f, 91.7f};
		static const float innerMs[8] = {11.3f, 13.1f, 9.7f, 15.7f, 12.1f, 17.3f, 10.3f, 14.9f};
		const auto len = [rate](float ms) { return (size_t)std::lround(ms * rate / 1000.0f) | 1; };
		for (int c = 0; c < 2; c++) {
			pre[c].resize(len(p.predelay));
			for (int i = 0; i < 4; i++)
				diff[c][i].resize(len(diffMs[c][i] * std::sqrt(p.size / 100)));
			cut[c] = Biquad();
			cut[c].set('H', 200, 0.707f, 0, rate);
			soft[c] = Biquad();
		}
		for (int i = 0; i < 8; i++) {
			line[i].resize(len(lineMs[i] * p.size / 100));
			inner[i].resize(len(innerMs[i] * p.size / 100));
			seconds[i] = (lineMs[i] + innerMs[i]) * p.size / 100000.0f;
			low[i] = 0;
		}
		tune(p, rate);
	}
	/* Panjang gema dan terangnya bisa diubah sambil jalan. */
	void tune(const VoiceParams &p, float rate)
	{
		float energy = 0;
		for (int i = 0; i < 8; i++) {
			gain[i] = std::pow(10.0f, -3.0f * seconds[i] / p.decay);
			energy += gain[i] * gain[i] / 8;
		}
		for (auto &s : soft)
			s.set('L', std::min(p.bright * 1.6f, 12000.0f), 0.707f, 0, rate);
		damp = 1.0f - std::exp(-2 * PI * p.bright / rate);
		/* Samakan kekerasan gema untuk semua ukuran ruang, supaya angka `wet` berarti sama. */
		norm = std::sqrt(1.0f - energy) * 1.55f;
	}
	void run(float inL, float inR, float &outL, float &outR)
	{
		float in[2] = {inL, inR};
		for (int c = 0; c < 2; c++) {
			float x = soft[c].run(cut[c].run(in[c]));
			const float d = pre[c].read();
			pre[c].write(x + 1e-18f);
			x = d;
			for (auto &a : diff[c])
				x = a.allpass(x, 0.62f);
			in[c] = x;
		}
		float v[8], sum = 0;
		for (int i = 0; i < 8; i++) {
			low[i] += damp * (line[i].read() - low[i]);
			v[i] = low[i] * gain[i];
			sum += v[i];
		}
		sum *= 0.25f; /* matriks Householder: energi tetap, semua jalur tercampur */
		for (int i = 0; i < 8; i++)
			line[i].write(inner[i].allpass(v[i] - sum + in[i & 1] * 0.5f, 0.5f));
		outL = norm * (v[0] - v[2] + v[4] - v[6] + 0.5f * (v[1] + v[5]));
		outR = norm * (v[1] - v[3] + v[5] - v[7] + 0.5f * (v[0] + v[4]));
	}

private:
	Delay pre[2], diff[2][4], line[8], inner[8];
	Biquad cut[2], soft[2];
	float gain[8] = {}, low[8] = {}, seconds[8] = {}, damp = 1, norm = 0;
};
} // namespace fx

class VoiceFx {
public:
	/* `dual` = kanal kiri dan kanan adalah dua mic berbeda, digabung ke tengah.
	 * Aman dipanggil terus saat kenop diputar: yang tidak berubah tidak disentuh. */
	void configure(const VoiceParams &next, float sampleRate, bool dualMics)
	{
		const bool fresh = sampleRate != rate;
		const VoiceParams old = p;
		p = next;
		rate = sampleRate;
		dual = dualMics;
		if (fresh)
			reset();
		const float cut = p.cleanOn ? p.lowcut : 60;
		const float eq[4][4] = {{'l', 150, 0.7f, p.bass}, {'p', 330, 1.0f, p.mud},
					{'p', 3200, 0.8f, p.presence}, {'h', 9500, 0.7f, p.air}};
		for (Channel &c : ch) {
			c.hp[0].set('H', cut, 0.541f, 0, rate);
			c.hp[1].set('H', cut, 1.307f, 0, rate);
			for (int i = 0; i < 4; i++)
				c.eq[i].set((char)eq[i][0], eq[i][1], eq[i][2], eq[i][3], rate);
			c.split.set('L', 5500, 0.707f, 0, rate);
			c.body.set('L', 220, 0.707f, 0, rate);
			c.tape.set('h', 7000, 0.7f, -3.5f * p.drive / 100, rate);
		}
		if (fresh || p.size != old.size || p.predelay != old.predelay)
			reverb.resize(p, rate);
		else
			reverb.tune(p, rate);
		attK = fx::smooth(p.attack / 1000, rate);
		relK = fx::smooth(p.release / 1000, rate);
		slope = 1.0f / p.ratio - 1.0f;
		/* Kembalikan volume yang hilang karena dipadatkan. Dengan perata volume, hasilnya sekitar -16 LUFS. */
		makeup = (p.level > 0 ? 2.35f : 0.0f) - slope * std::max(0.0f, -16.0f - p.threshold);
		goal[IN] = p.ampOn ? fx::toGain(p.gain) : 1;
		goal[WET] = p.roomOn ? p.wet / 100 : 0;
		goal[OUT] = fx::toGain(p.volume);
		goal[SIDE] = p.width / 100;
		goal[DRIVE] = p.drive / 100;
		goal[BLEND] = p.ampOn ? p.blend / 100 : 0;
		if (fresh)
			std::copy(goal, goal + KNOBS, now);
		mend = fresh ? 0 : 4; /* EQ butuh beberapa sampel untuk tenang */
	}

	void process(float *left, float *right, uint32_t frames)
	{
		const bool two = right != nullptr;
		float *data[2] = {left, right};
		const int n = two ? 2 : 1;
		const bool touched = p.cleanOn || p.toneOn || p.ampOn || p.compOn || p.roomOn || p.volume != 0 ||
				     p.width != 100 || (dual && two);
		for (uint32_t i = 0; i < frames; i++) {
			for (int k = 0; k < KNOBS; k++)
				now[k] += knobK * (goal[k] - now[k]);
			float x[2] = {}, w[2] = {1, 1};
			for (int c = 0; c < n; c++) {
				Channel &k = ch[c];
				const float raw = std::isfinite(data[c][i]) ? data[c][i] : 0.0f;
				const float clean = k.hp[1].run(k.hp[0].run(raw));
				const float e = clean * clean;
				k.meter += meterK * (e - k.meter);
				k.share += (e > k.share ? fastK : slowK) * (e - k.share);
				x[c] = (p.cleanOn ? clean : raw) * now[IN];
			}
			if (dual && two) {
				/* Bagi volume menurut siapa yang bicara, supaya bocoran ke mic sebelah tidak dobel. */
				const float a = std::sqrt(ch[0].share) + 1e-7f, b = std::sqrt(ch[1].share) + 1e-7f;
				w[0] = a / (a + b);
				w[1] = b / (a + b);
			}
			if (p.toneOn)
				for (int c = 0; c < n; c++)
					for (fx::Biquad &b : ch[c].eq)
						x[c] = b.run(x[c]);
			if (p.compOn) {
				if (dual && two) {
					for (int c = 0; c < 2; c++)
						x[c] *= control(ch[c], x[c] * x[c], w[c] > 0.6f);
				} else {
					/* Kiri dan kanan memakai pengatur yang sama, supaya posisi suara tidak goyang. */
					const float g = control(ch[0], two ? std::max(x[0] * x[0], x[1] * x[1]) : x[0] * x[0], true);
					x[0] *= g;
					x[1] *= g;
				}
			}
			for (int c = 0; c < n; c++) {
				if (p.cleanOn && p.deess > 0)
					x[c] = deess(ch[c], x[c]);
				if (now[BLEND] > 0.0005f)
					x[c] = amp(ch[c], x[c]);
			}
			if (dual && two)
				x[0] = x[1] = x[0] * w[0] + x[1] * w[1];
			if (now[WET] > 0.0005f) {
				float l, r;
				reverb.run(x[0], two ? x[1] : x[0], l, r);
				x[0] += now[WET] * (two ? l : (l + r) * 0.5f);
				x[1] += now[WET] * r;
			}
			if (two) {
				const float mid = (x[0] + x[1]) * 0.5f, side = (x[0] - x[1]) * 0.5f * now[SIDE];
				x[0] = mid + side;
				x[1] = mid - side;
			}
			for (int c = 0; c < n; c++) {
				x[c] *= now[OUT];
				/* Pengaturan baru saja berubah: sambung dari sampel terakhir, lalu lepas pelan, supaya tidak klik. */
				if (mend)
					ch[c].jump = ch[c].last - x[c];
				ch[c].jump *= mendK;
				x[c] += ch[c].jump;
				ch[c].last = x[c];
			}
			mend -= mend > 0;
			if (touched)
				limit(x, n);
			else
				for (int c = 0; c < n; c++) { /* tundaan tetap sama walau tanpa efek */
					const float d = ahead[c].read();
					ahead[c].write(x[c]);
					x[c] = d;
				}
			float e = 0;
			for (int c = 0; c < n; c++) {
				data[c][i] = x[c];
				e = std::max(e, x[c] * x[c]);
			}
			outMeter += meterK * (e - outMeter);
		}
	}

	/* Keras suara mic sebelum diolah, dB. Dipakai untuk tahu siapa yang bicara. */
	float meterDb(int c) const { return fx::toDb(ch[c].meter); }
	float outDb() const { return fx::toDb(outMeter); }

private:
	enum { IN, WET, OUT, SIDE, DRIVE, BLEND, KNOBS };
	struct Channel {
		fx::Biquad hp[2], eq[4], split, body, tape;
		float meter = 0, share = 0, level = 0, gainDb = 0, talked = 0, comp = 0, hi = 0, full = 0;
		float dcIn = 0, dcOut = 0, last = 0, jump = 0;
	};

	void reset()
	{
		for (Channel &c : ch)
			c = Channel();
		look = std::max<size_t>(1, (size_t)(rate * 0.002f));
		for (auto &d : ahead)
			d.resize(look);
		avg.resize(look);
		std::fill(avg.buf.begin(), avg.buf.end(), 1.0f);
		avgSum = (double)look;
		held = 1;
		hold = 0;
		outMeter = 0;
		knobK = fx::smooth(0.02f, rate); /* putaran kenop dihaluskan supaya tidak berbunyi */
		mendK = 1.0f - fx::smooth(0.006f, rate);
		meterK = fx::smooth(0.05f, rate);
		fastK = fx::smooth(0.01f, rate);
		slowK = fx::smooth(0.15f, rate);
		levelK = fx::smooth(0.4f, rate);
		essK = fx::smooth(0.002f, rate);
		limK = fx::smooth(0.08f, rate);
	}

	float control(Channel &k, float e, bool own)
	{
		/* Perata volume: pelan, dan diam saat jeda supaya bising tidak ikut naik. */
		k.level += levelK * (e - k.level);
		if (own && e > 0 && k.level > 3e-6f) { /* di atas -55 dB */
			const float want = std::clamp(-23.0f - fx::toDb(k.level), -p.level, p.level);
			k.talked += 1.0f / rate;
			/* Cepat menemukan level di awal. Setelah itu lebih pelan kalau kompresornya lembut. */
			const float tau = k.talked < 2.0f ? 0.4f : p.ratio >= 2.5f ? 2.5f : 6.0f;
			k.gainDb += (want - k.gainDb) / (tau * rate);
		}
		const float over = fx::toDb(e) + k.gainDb - p.threshold;
		const float cut = over <= -3 ? 0 : over >= 3 ? slope * over : slope * (over + 3) * (over + 3) / 12;
		k.comp += (cut < k.comp ? attK : relK) * (cut - k.comp);
		return fx::toGain(k.gainDb + k.comp + makeup);
	}

	float deess(Channel &k, float x)
	{
		const float lowPart = k.split.run(x), high = x - lowPart;
		k.hi += essK * 0.5f * (high * high - k.hi);
		k.full += essK * 0.2f * (x * x - k.full);
		if (k.hi < 1e-7f)
			return x;
		const float over = fx::toDb(k.hi) - fx::toDb(k.full) + 7.0f;
		return over <= 0 ? x : lowPart + high * fx::toGain(-std::min(over, p.deess));
	}

	/* Ampli: menambah harmonik, bukan sekadar mengeraskan. Volume kira-kira tetap saat drive dinaikkan. */
	float amp(Channel &k, float x)
	{
		const float d = std::max(now[DRIVE], 1e-4f), push = 1.0f + 7.0f * d;
		const float even = push * 0.25f / std::tanh(push * 0.25f); /* penyeimbang volume di level bicara */
		float y;
		if (p.model < 0.5f) { /* tabung: tidak simetris, terasa hangat */
			const float bias = 0.35f * d;
			y = (std::tanh(push * x + bias) - std::tanh(bias)) / push * even;
		} else if (p.model < 1.5f) { /* trafo: nada rendah yang menebal */
			const float low = k.body.run(x);
			const float hard = push * 1.6f;
			y = x - low + std::tanh(hard * low) * 0.25f / std::tanh(hard * 0.25f);
		} else { /* pita: puncak melunak, nada tinggi sedikit turun */
			y = k.tape.run(std::tanh(push * x) / push * even);
		}
		/* Buang arus searah dari model tabung. */
		k.dcOut = y - k.dcIn + 0.9987f * k.dcOut;
		k.dcIn = y;
		return x + now[BLEND] * (k.dcOut - x);
	}

	/* Limiter -1 dB dengan intip 2 ms, supaya tidak pecah. */
	void limit(float *x, int n)
	{
		constexpr float ceiling = 0.891f;
		float peak = 0;
		for (int c = 0; c < n; c++)
			peak = std::max(peak, std::fabs(x[c]));
		const float need = peak > ceiling ? ceiling / peak : 1.0f;
		if (need <= held) {
			held = need;
			hold = (int)look + 1;
		} else if (hold > 0) {
			hold--;
		} else {
			held = std::min(need, held + limK * (1.0f - held));
		}
		avgSum += (double)held - avg.read();
		avg.write(held);
		const float g = (float)(avgSum / (double)look);
		for (int c = 0; c < n; c++) {
			const float d = ahead[c].read();
			ahead[c].write(x[c]);
			x[c] = std::clamp(d * g, -ceiling, ceiling);
		}
	}

	VoiceParams p;
	float rate = 0, slope = 0, makeup = 0;
	float goal[KNOBS] = {}, now[KNOBS] = {};
	bool dual = false;
	int mend = 0;
	Channel ch[2];
	fx::Reverb reverb;
	fx::Delay ahead[2], avg;
	size_t look = 1;
	double avgSum = 1;
	float held = 1, outMeter = 0;
	int hold = 0;
	float knobK = 0, mendK = 0, meterK = 0, fastK = 0, slowK = 0, levelK = 0, attK = 0, relK = 0, essK = 0, limK = 0;
};
