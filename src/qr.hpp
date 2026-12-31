#pragma once
/* Pembuat kode QR seperlunya: teks sampai 78 huruf, versi 4, koreksi level L. C++ murni. */
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

class QrCode {
public:
	static constexpr int SIZE = 33;
	static constexpr size_t MAX_TEXT = 78;

	/* text harus ASCII dan tidak lebih dari MAX_TEXT */
	explicit QrCode(const std::string &text)
	{
		drawPatterns();
		drawData(withCorrection(encode(text)));
		int best = 0;
		long lowest = -1;
		for (int mask = 0; mask < 8; mask++) {
			applyMask(mask);
			drawFormat(mask);
			const long score = penalty();
			if (lowest < 0 || score < lowest) {
				lowest = score;
				best = mask;
			}
			applyMask(mask); /* XOR dua kali = kembali */
		}
		applyMask(best);
		drawFormat(best);
	}
	bool dark(int x, int y) const { return cell[y][x]; }

private:
	static constexpr int DATA = 80, CHECK = 20;
	using Grid = std::array<std::array<bool, SIZE>, SIZE>;
	Grid cell{}, fixed{};

	static std::vector<uint8_t> encode(const std::string &text)
	{
		std::vector<bool> bits;
		auto put = [&bits](unsigned v, int n) {
			while (n--)
				bits.push_back((v >> n) & 1);
		};
		const size_t length = std::min(text.size(), MAX_TEXT);
		put(4, 4); /* mode byte */
		put((unsigned)length, 8);
		for (size_t i = 0; i < length; i++)
			put((uint8_t)text[i], 8);
		put(0, 4);
		std::vector<uint8_t> out(bits.size() / 8);
		for (size_t i = 0; i < out.size() * 8; i++)
			out[i / 8] = (uint8_t)(out[i / 8] << 1 | bits[i]);
		for (uint8_t pad = 0xEC; out.size() < DATA; pad ^= 0xEC ^ 0x11)
			out.push_back(pad);
		out.resize(DATA);
		return out;
	}

	static uint8_t times(uint8_t a, uint8_t b)
	{
		int r = 0;
		for (int i = 7; i >= 0; i--) {
			r = (r << 1) ^ ((r >> 7) * 0x11D);
			r ^= ((b >> i) & 1) * a;
		}
		return (uint8_t)r;
	}

	/* Reed-Solomon */
	static std::vector<uint8_t> withCorrection(std::vector<uint8_t> data)
	{
		std::vector<uint8_t> divisor(CHECK), rest(CHECK);
		divisor[CHECK - 1] = 1;
		uint8_t root = 1;
		for (int i = 0; i < CHECK; i++) {
			for (int j = 0; j < CHECK; j++) {
				divisor[j] = times(divisor[j], root);
				if (j + 1 < CHECK)
					divisor[j] ^= divisor[j + 1];
			}
			root = times(root, 2);
		}
		for (uint8_t b : data) {
			const uint8_t factor = b ^ rest[0];
			rest.erase(rest.begin());
			rest.push_back(0);
			for (int j = 0; j < CHECK; j++)
				rest[j] ^= times(divisor[j], factor);
		}
		data.insert(data.end(), rest.begin(), rest.end());
		return data;
	}

	void set(int x, int y, bool on)
	{
		cell[y][x] = on;
		fixed[y][x] = true;
	}

	void drawPatterns()
	{
		for (int i = 0; i < SIZE; i++) {
			set(6, i, i % 2 == 0);
			set(i, 6, i % 2 == 0);
		}
		const int corners[3][2] = {{3, 3}, {SIZE - 4, 3}, {3, SIZE - 4}};
		for (const auto &c : corners)
			for (int dy = -4; dy <= 4; dy++)
				for (int dx = -4; dx <= 4; dx++) {
					const int x = c[0] + dx, y = c[1] + dy, d = std::max(std::abs(dx), std::abs(dy));
					if (x >= 0 && x < SIZE && y >= 0 && y < SIZE)
						set(x, y, d != 2 && d != 4);
				}
		for (int dy = -2; dy <= 2; dy++)
			for (int dx = -2; dx <= 2; dx++)
				set(26 + dx, 26 + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
		drawFormat(0);
	}

	void drawFormat(int mask)
	{
		const int data = 1 << 3 | mask;
		int rest = data;
		for (int i = 0; i < 10; i++)
			rest = (rest << 1) ^ ((rest >> 9) * 0x537);
		const int bits = (data << 10 | rest) ^ 0x5412;
		auto bit = [bits](int i) { return ((bits >> i) & 1) != 0; };
		for (int i = 0; i <= 5; i++)
			set(8, i, bit(i));
		set(8, 7, bit(6));
		set(8, 8, bit(7));
		set(7, 8, bit(8));
		for (int i = 9; i < 15; i++)
			set(14 - i, 8, bit(i));
		for (int i = 0; i < 8; i++)
			set(SIZE - 1 - i, 8, bit(i));
		for (int i = 8; i < 15; i++)
			set(8, SIZE - 15 + i, bit(i));
		set(8, SIZE - 8, true);
	}

	void drawData(const std::vector<uint8_t> &data)
	{
		size_t i = 0;
		for (int right = SIZE - 1; right >= 1; right -= 2) {
			if (right == 6)
				right = 5;
			for (int step = 0; step < SIZE; step++)
				for (int j = 0; j < 2; j++) {
					const int x = right - j, y = ((right + 1) & 2) == 0 ? SIZE - 1 - step : step;
					if (!fixed[y][x] && i < data.size() * 8) {
						cell[y][x] = (data[i / 8] >> (7 - i % 8)) & 1;
						i++;
					}
				}
		}
	}

	void applyMask(int mask)
	{
		for (int y = 0; y < SIZE; y++)
			for (int x = 0; x < SIZE; x++) {
				bool flip = false;
				switch (mask) {
				case 0: flip = (x + y) % 2 == 0; break;
				case 1: flip = y % 2 == 0; break;
				case 2: flip = x % 3 == 0; break;
				case 3: flip = (x + y) % 3 == 0; break;
				case 4: flip = (x / 3 + y / 2) % 2 == 0; break;
				case 5: flip = x * y % 2 + x * y % 3 == 0; break;
				case 6: flip = (x * y % 2 + x * y % 3) % 2 == 0; break;
				default: flip = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
				}
				if (flip && !fixed[y][x])
					cell[y][x] = !cell[y][x];
			}
	}

	/* Makin kecil makin mudah dibaca kamera: hindari deret panjang, kotak 2x2, dan pola mirip sudut. */
	long penalty() const
	{
		long score = 0;
		int darkCount = 0;
		for (int turn = 0; turn < 2; turn++)
			for (int a = 0; a < SIZE; a++) {
				int run = 0;
				unsigned last = 0;
				bool before = false;
				for (int b = 0; b < SIZE; b++) {
					const bool on = turn ? cell[b][a] : cell[a][b];
					darkCount += !turn && on;
					run = b && on == before ? run + 1 : 1;
					score += run == 5 ? 3 : run > 5 ? 1 : 0;
					before = on;
					last = (last << 1 | (on ? 1u : 0u)) & 0x7FF;
					if (b >= 10 && (last == 0x5D0 || last == 0x05D))
						score += 40;
				}
			}
		for (int y = 1; y < SIZE; y++)
			for (int x = 1; x < SIZE; x++)
				if (cell[y][x] == cell[y - 1][x] && cell[y][x] == cell[y][x - 1] && cell[y][x] == cell[y - 1][x - 1])
					score += 3;
		return score + std::abs(darkCount * 20 - SIZE * SIZE * 10) / (SIZE * SIZE) * 10;
	}
};
