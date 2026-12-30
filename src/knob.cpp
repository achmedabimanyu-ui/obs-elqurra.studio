#include "knob.hpp"
#include <QApplication>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

static constexpr int STEPS = 1000;

/* Dilihat dari jendela, karena latar widget di dalam kartu dibuat tembus pandang. */
static bool darkTheme(const QWidget *w)
{
	const QWidget *main = w->window()->parentWidget();
	return (main ? main : w->window())->palette().color(QPalette::Window).lightness() < 128;
}

Knob::Knob(const VoiceParam &i, const QString &t, const QColor &c, int d, QWidget *parent)
	: QDial(parent), info(i), color(c), title(t), diameter(d)
{
	setRange(0, STEPS);
	setSingleStep(10);
	setPageStep(100);
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::SizeVerCursor);
	setAccessibleName(title);
	connect(this, &QDial::valueChanged, this, [this](int pos) {
		exact = toReal(pos);
		setAccessibleDescription(text());
		update();
		emit turned(exact);
	});
}

float Knob::toReal(int pos) const
{
	const float f = (float)pos / STEPS;
	if (logarithmic() && info.min > 0)
		return info.min * std::pow(info.max / info.min, f);
	if (logarithmic()) /* mulai dari nol: kuadrat, supaya nilai kecil mudah diatur */
		return info.max * f * f;
	return info.min + (info.max - info.min) * f;
}

int Knob::toPos(float v) const
{
	float f;
	if (logarithmic() && info.min > 0)
		f = std::log(v / info.min) / std::log(info.max / info.min);
	else if (logarithmic())
		f = std::sqrt(v / info.max);
	else
		f = (v - info.min) / (info.max - info.min);
	return std::clamp((int)std::lround(f * STEPS), 0, STEPS);
}

float Knob::real() const
{
	return exact;
}

void Knob::setReal(float v)
{
	blockSignals(true);
	setValue(toPos(v));
	blockSignals(false);
	exact = v;
	setAccessibleDescription(text());
	update();
}

QString Knob::text() const
{
	const auto num = [](float v, int dec) { return QLocale().toString((double)v, 'f', dec); };
	switch (info.unit) {
	case 'd': return (info.min < 0 && exact > 0.04f ? "+" : "") + num(std::fabs(exact) < 0.05f ? 0 : exact, 1) + " dB";
	case '%': return num(exact, 0) + "%";
	case 'h': return exact >= 1000 ? num(exact / 1000, 1) + " kHz" : num(exact, 0) + " Hz";
	case 's': return num(exact, 1) + " s";
	case 'm': return num(exact, 0) + " ms";
	case ':': return num(exact, 1) + ":1";
	default: return num(exact, 0);
	}
}

void Knob::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const bool dark = darkTheme(this);
	const double line = diameter >= 60 ? 4.5 : 3;
	const QRectF ring = QRectF((width() - diameter) / 2.0, (height() - diameter) / 2.0, diameter, diameter)
				    .adjusted(line, line, -line, -line);
	const QColor tone = isEnabled() ? color : QColor(128, 128, 128, 110);

	/* Busur 270 derajat. Nilai plus-minus diisi mulai dari tengah. */
	const double at = (double)value() / STEPS;
	const double from = info.unit == 'd' && info.min < 0 && info.max > 0 ? -info.min / (info.max - info.min) : 0;
	const auto angle = [](double f) { return 225.0 - 270.0 * f; };
	p.setPen(QPen(dark ? QColor(255, 255, 255, 32) : QColor(0, 0, 0, 38), line, Qt::SolidLine, Qt::RoundCap));
	p.drawArc(ring, (int)(angle(0) * 16), -270 * 16);
	if (std::fabs(at - from) > 0.003) {
		p.setPen(QPen(tone, line, Qt::SolidLine, Qt::RoundCap));
		p.drawArc(ring, (int)(angle(from) * 16), (int)((angle(at) - angle(from)) * 16));
	}

	/* Badan kenop */
	const QRectF body = ring.adjusted(line * 1.5, line * 1.5, -line * 1.5, -line * 1.5);
	QLinearGradient shade(body.topLeft(), body.bottomLeft());
	shade.setColorAt(0, dark ? QColor("#565C6C") : QColor("#FFFFFF"));
	shade.setColorAt(1, dark ? QColor("#343946") : QColor("#DADDE4"));
	p.setPen(QPen(hasFocus() ? tone : dark ? QColor(0, 0, 0, 90) : QColor(0, 0, 0, 50), hasFocus() ? 1.6 : 1));
	p.setBrush(shade);
	p.drawEllipse(body);
	const double rad = angle(at) * 3.14159265358979 / 180, r = body.width() / 2;
	const QPointF dir(std::cos(rad), -std::sin(rad));
	p.setPen(QPen(isEnabled() ? (dark ? Qt::white : QColor("#23262E")) : QColor(128, 128, 128), diameter >= 60 ? 3 : 2,
		      Qt::SolidLine, Qt::RoundCap));
	p.drawLine(body.center() + dir * r * 0.45, body.center() + dir * r * 0.8);
}

void Knob::mousePressEvent(QMouseEvent *e)
{
	if (e->button() != Qt::LeftButton)
		return;
	/* Dikenali sendiri: Qt tidak selalu mengirim kejadian klik ganda. */
	const bool twice = lastPress && e->timestamp() - lastPress < (quint64)QApplication::doubleClickInterval() &&
			   (e->globalPosition() - pressAt).manhattanLength() < 6;
	lastPress = twice ? 0 : e->timestamp();
	pressAt = grabAt = e->globalPosition();
	if (twice)
		goHome();
	grabPos = value();
	setSliderDown(true);
}

void Knob::mouseMoveEvent(QMouseEvent *e)
{
	if (!(e->buttons() & Qt::LeftButton))
		return;
	const QPointF d = e->globalPosition() - grabAt;
	/* Tahan Shift untuk gerakan halus. */
	grabPos += (d.x() - d.y()) * (e->modifiers() & Qt::ShiftModifier ? 1.0 : 5.0);
	grabPos = std::clamp(grabPos, 0.0, (double)STEPS);
	grabAt = e->globalPosition();
	setValue((int)std::lround(grabPos));
}

void Knob::mouseReleaseEvent(QMouseEvent *)
{
	setSliderDown(false);
}

void Knob::mouseDoubleClickEvent(QMouseEvent *)
{
	goHome();
}

void Knob::goHome()
{
	setReal(home);
	emit turned(home);
}

void Knob::wheelEvent(QWheelEvent *e)
{
	/* Hanya kalau kenop sudah diklik, supaya menggulir jendela tidak mengubah suara. */
	if (hasFocus())
		setValue(value() + (e->angleDelta().y() > 0 ? 15 : -15));
	else
		e->ignore();
}

Switch::Switch(const QColor &c, QWidget *parent) : QAbstractButton(parent), color(c)
{
	setCheckable(true);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void Switch::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const bool dark = darkTheme(this);
	const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
	p.setPen(hasFocus() ? QPen(dark ? Qt::white : Qt::black, 1.2) : Qt::NoPen);
	p.setBrush(isChecked() ? color : dark ? QColor(255, 255, 255, 45) : QColor(0, 0, 0, 60));
	p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
	const double d = r.height() - 4;
	p.setPen(Qt::NoPen);
	p.setBrush(Qt::white);
	p.drawEllipse(QRectF(isChecked() ? r.right() - d - 2 : r.left() + 2, r.top() + 2, d, d));
}

LevelBar::LevelBar(QWidget *parent) : QWidget(parent)
{
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void LevelBar::setDb(float db)
{
	const float next = std::max(db, shown - 2.5f); /* turun pelan supaya mudah dibaca */
	if (std::fabs(next - shown) < 0.2f && next > -60)
		return;
	shown = std::max(next, -120.0f);
	update();
}

void LevelBar::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const bool dark = darkTheme(this);
	const QRectF r(0, (height() - 6) / 2.0, width(), 6);
	p.setPen(Qt::NoPen);
	p.setBrush(dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 34));
	p.drawRoundedRect(r, 3, 3);
	const double f = std::clamp((shown + 60.0) / 60.0, 0.0, 1.0);
	if (f <= 0.01)
		return;
	QLinearGradient g(0, 0, width(), 0);
	g.setColorAt(0, QColor("#2FBF9F"));
	g.setColorAt(0.72, QColor("#2FBF9F"));
	g.setColorAt(0.86, QColor("#F5B94A"));
	g.setColorAt(1, QColor("#E5484D"));
	p.setBrush(g);
	p.drawRoundedRect(QRectF(0, r.top(), width() * f, 6), 3, 3);
}
