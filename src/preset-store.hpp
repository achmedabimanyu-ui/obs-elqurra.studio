#pragma once
#include "voice-fx.hpp"
#include <obs.hpp>
#include <QMap>
#include <QString>

/* Preset suara buatan sendiri. Disimpan di folder pengaturan OBS, jadi dipakai semua koleksi scene.
 * Preset bawaan tidak pernah ditimpa. */
namespace PresetStore {
extern const QString PREFIX; /* awalan id preset buatan sendiri */
QMap<QString, VoiceParams> all(); /* nama -> setelan */
bool save(const QString &name, const VoiceParams &p);
bool remove(const QString &name);
bool exists(const QString &id); /* id bawaan atau "my:<nama>" */
/* Setelan sebuah preset. Kalau presetnya tidak ada, pakai `fallback`. */
VoiceParams find(const QString &id, const VoiceParams &fallback);
void write(obs_data_t *data, const VoiceParams &p);
void read(obs_data_t *data, VoiceParams &p); /* kunci yang tidak ada dibiarkan */
}
