#pragma once
#include "voice-fx.hpp"
#include <QAbstractButton>
#include <QColor>
#include <QDial>
#include <QLabel>

/* Satu "pt" di Mac lebih kecil daripada di Windows. Ubah ke px supaya ukurannya sama. */
inline QString fontSizes(QString qss)
{
#ifdef __APPLE__
	qss.replace("font-size: 8pt", "font-size: 11px").replace("font-size: 10pt", "font-size: 13px");
#endif
	return qss;
}

/* Kenop putar. Tarik ke atas atau bawah, tombol panah, atau roda mouse setelah diklik.
 * Klik dua kali mengembalikan ke nilai preset. */
class Knob : public QDial {
	Q_OBJECT
public:
	Knob(const VoiceParam &info, const QString &title, const QColor &color, int diameter, QWidget *parent = nullptr);
	void setReal(float v);  /* tanpa sinyal */
	void setHome(float v) { home = v; } /* nilai saat klik dua kali */
	float real() const;
	QString text() const;
	QSize sizeHint() const override { return {diameter + 6, diameter + 4}; }
	QSize minimumSizeHint() const override { return sizeHint(); }

	const VoiceParam &info;

signals:
	void turned(float v);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

private:
	float toReal(int pos) const;
	int toPos(float v) const;
	void goHome();
	bool logarithmic() const { return info.unit == 'h' || info.unit == 'm' || info.unit == 's'; }

	QColor color;
	QString title;
	int diameter;
	float home = 0;
	float exact = 0; /* nilai asli, supaya tidak bergeser karena pembulatan */
	double grabPos = 0;
	QPointF grabAt, pressAt;
	quint64 lastPress = 0;
};

/* Sakelar kecil untuk menyalakan satu modul. */
class Switch : public QAbstractButton {
public:
	Switch(const QColor &color, QWidget *parent = nullptr);
	QSize sizeHint() const override { return {30, 17}; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	QColor color;
};

/* Batang keras suara, -60 sampai 0 dB. */
class LevelBar : public QWidget {
public:
	explicit LevelBar(QWidget *parent = nullptr);
	void setDb(float db);
	QSize sizeHint() const override { return {120, 8}; }
	QSize minimumSizeHint() const override { return {40, 8}; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	float shown = -120;
};
