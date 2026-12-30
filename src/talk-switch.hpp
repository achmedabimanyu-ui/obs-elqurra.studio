#pragma once
/* Menentukan siapa yang sedang bicara dari keras suara tiap mic. C++ murni, bisa diuji di luar OBS. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

class TalkSwitch {
public:
	static constexpr int WIDE = -1; /* gambar lebar: bicara bersamaan, atau semua diam */

	int holdMs = 600;       /* harus bicara selama ini baru dianggap mengambil giliran */
	int minShotMs = 3000;   /* satu gambar bertahan paling sedikit selama ini */
	bool hasWide = true;

	void reset(int speakers, int64_t now, int start = WIDE)
	{
		people.assign(speakers, Person());
		shot = start;
		last = now;
		shotSince = now - minShotMs;
		quietSince = now;
		bothMs = 0;
	}

	int current() const { return shot; }
	bool talking(int i) const { return i >= 0 && i < (int)people.size() && people[i].share > 0.5f; }

	/* db: keras suara tiap mic. Mengembalikan gambar yang seharusnya tampil. */
	int update(const std::vector<float> &db, int64_t now)
	{
		const float dt = (float)std::clamp<int64_t>(now - last, 0, 500);
		last = now;
		const size_t n = std::min(db.size(), people.size());
		float loudest = -120;
		for (size_t i = 0; i < n; i++)
			loudest = std::max(loudest, db[i]);

		/* `share` = porsi bicara akhir-akhir ini. Lewat 0,5 tepat setelah bicara selama holdMs. */
		const float k = 1.0f - std::exp(-dt * 0.6931f / (float)std::max(holdMs, 50));
		int lead = -1, many = 0;
		for (size_t i = 0; i < n; i++) {
			Person &p = people[i];
			p.floor = db[i] < p.floor ? p.floor + (db[i] - p.floor) * std::min(1.0f, dt / 150)
						  : std::min(p.floor + dt * 0.0005f, -40.0f);
			/* Lebih pelan 9 dB dari yang paling keras = bocoran suara orang lain. */
			const bool on = db[i] > std::max(-50.0f, p.floor + 9) && db[i] > loudest - 9;
			if (on)
				p.heard = now;
			const bool active = on || (now - p.heard < 200 && db[i] > loudest - 9);
			p.share += k * ((active ? 1.0f : 0.0f) - p.share);
			many += p.share > 0.45f;
			if (lead < 0 || p.share > people[lead].share)
				lead = (int)i;
			if (active)
				quietSince = now;
		}
		bothMs = many > 1 ? bothMs + (int64_t)dt : 0;

		int want = shot;
		if (hasWide && bothMs >= 1200)
			want = WIDE;
		else if (many > 1 && shot == WIDE)
			want = WIDE; /* masih bersahutan */
		else if (lead >= 0 && people[lead].share > 0.5f)
			want = lead;
		else if (hasWide && now - quietSince >= 4000)
			want = WIDE;
		if (want != shot && now - shotSince >= minShotMs) {
			shot = want;
			shotSince = now;
		}
		return shot;
	}

private:
	struct Person {
		float floor = -60, share = 0;
		int64_t heard = -100000;
	};
	std::vector<Person> people;
	int shot = WIDE;
	int64_t last = 0, shotSince = 0, quietSince = 0, bothMs = 0;
};
