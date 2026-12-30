#pragma once
#include "voice-fx.hpp"
#include <obs.hpp>
#include <QString>
#include <functional>

/* Filter suara "El Qurra Suara". Setelannya tersimpan di source audionya sendiri, jadi ikut koleksi scene. */
void registerVoiceFilter(std::function<void(obs_source_t *)> openStudio);

namespace Voice {
struct State {
	QString preset = "none"; /* id bawaan, atau "my:<nama>" */
	VoiceParams params;
};
State state(obs_source_t *source);
void apply(obs_source_t *source, const State &state);
/* Dua mic dalam satu input: kiri dan kanan diolah terpisah, lalu digabung ke tengah. */
bool dual(obs_source_t *source);
void setDual(obs_source_t *source, bool on);
void ensure(obs_source_t *source); /* pasang filter tanpa efek, supaya keras suaranya bisa dibaca */
/* Dengarkan suara asli sebentar, untuk membandingkan. Tidak disimpan. */
void setBypass(obs_source_t *source, bool on);
/* Keras suara dalam dB sebelum diolah. side: 0 = keduanya, 1 = kiri, 2 = kanan. */
float level(obs_source_t *source, int side);
float outLevel(obs_source_t *source); /* sesudah diolah */
}
