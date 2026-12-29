#pragma once
#include <obs.hpp>
#include <QList>
#include <QString>
#include <QStringList>

/* Satu output layar: nama sendiri, scene yang tampil penuh, dan layar tujuan. */
struct OutputCfg {
	QString name;   /* kosong = nama bawaan */
	QString scene;  /* UUID */
	QString screen; /* QScreen::name() */
};

/* Pengaturan plugin. Disimpan di dalam file scene collection OBS, jadi ikut
 * saat koleksi diganti nama, diduplikat, atau diekspor. */
struct Settings {
	static constexpr int OUTPUT_MIN = 1;
	static constexpr int OUTPUT_MAX = 6;
	static constexpr int OUTPUT_DEFAULT = 3;

	QString folder;
	QString encoder = "auto";     /* "auto" atau id encoder OBS */
	QString quality = "balanced"; /* small | balanced | high */
	QString guide = "track:1";    /* "track:N" atau UUID source audio */
	int minFreeGB = 5;
	QStringList isoSources;       /* UUID */
	QList<OutputCfg> outputs;     /* jumlahnya diatur di Pengaturan */

	Settings();
	void save(obs_data_t *root) const;
	/* Koleksi tanpa data memakai folder/encoder yang sedang aktif. */
	void load(obs_data_t *root);
};
