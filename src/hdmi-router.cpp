#include "hdmi-router.hpp"
#include <obs.hpp>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWidget>
#include <algorithm>
#include <mutex>
#if defined(__APPLE__)
#include "mac-window.hpp"
#elif !defined(_WIN32)
#include <obs-nix-platform.h>
#endif

class OutputWindow : public QWidget {
public:
	OutputWindow(HdmiRouter *router_, const QString &screenName_)
		: QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
		  router(router_), screenName(screenName_)
	{
		setAttribute(Qt::WA_PaintOnScreen);
		setAttribute(Qt::WA_StaticContents);
		setAttribute(Qt::WA_NoSystemBackground);
		setAttribute(Qt::WA_OpaquePaintEvent);
		setAttribute(Qt::WA_DontCreateNativeAncestors);
		setAttribute(Qt::WA_NativeWindow);
		setAttribute(Qt::WA_ShowWithoutActivating);
		setAttribute(Qt::WA_QuitOnClose, false);
		setCursor(Qt::BlankCursor);
		setWindowTitle("El Qurra Studio - Output " + screenName);
	}

	~OutputWindow() override
	{
		if (display) {
			obs_display_remove_draw_callback(display, draw, this);
			obs_display_destroy(display);
		}
		setScene(nullptr);
	}

	void setScene(obs_source_t *next)
	{
		OBSSource prev;
		/* "active", bukan hanya "showing": kalau tidak, video di scene ini tidak diputar.
		 * Audionya tetap tidak masuk ke Program karena bukan bagian dari main view. */
		if (next)
			obs_source_inc_active(next);
		{
			std::lock_guard<std::mutex> lock(mutex);
			prev = scene;
			scene = next;
		}
		if (prev)
			obs_source_dec_active(prev);
	}

	bool createDisplay()
	{
		gs_init_data init = {};
		init.cx = pixelW();
		init.cy = pixelH();
		init.format = GS_BGRA;
		init.zsformat = GS_ZS_NONE;
#ifdef _WIN32
		init.window.hwnd = reinterpret_cast<void *>(winId());
#elif defined(__APPLE__)
		init.window.view = reinterpret_cast<id>(winId());
#else
		init.window.id = winId();
		init.window.display = obs_get_nix_platform_display();
#endif
		display = obs_display_create(&init, 0xFF000000);
		if (!display)
			return false;
		obs_display_add_draw_callback(display, draw, this);
		return true;
	}

	QPaintEngine *paintEngine() const override { return nullptr; }

protected:
	void resizeEvent(QResizeEvent *) override
	{
		if (display)
			obs_display_resize(display, pixelW(), pixelH());
	}
	void keyPressEvent(QKeyEvent *e) override
	{
		if (e->key() == Qt::Key_Escape)
			router->close(screenName);
	}
	void mouseDoubleClickEvent(QMouseEvent *) override { router->close(screenName); }
	void closeEvent(QCloseEvent *e) override
	{
		e->ignore();
		router->close(screenName);
	}

private:
	uint32_t pixelW() const { return (uint32_t)std::max(1, qRound(width() * devicePixelRatioF())); }
	uint32_t pixelH() const { return (uint32_t)std::max(1, qRound(height() * devicePixelRatioF())); }

	static void draw(void *param, uint32_t cx, uint32_t cy)
	{
		auto *self = static_cast<OutputWindow *>(param);
		OBSSource src;
		{
			std::lock_guard<std::mutex> lock(self->mutex);
			src = self->scene;
		}
		const uint32_t w = src ? obs_source_get_width(src) : 0;
		const uint32_t h = src ? obs_source_get_height(src) : 0;
		if (!w || !h)
			return;

		const double scale = std::min((double)cx / w, (double)cy / h);
		const int vw = (int)(w * scale + 0.5), vh = (int)(h * scale + 0.5);

		gs_viewport_push();
		gs_projection_push();
		gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
		gs_set_viewport(((int)cx - vw) / 2, ((int)cy - vh) / 2, vw, vh);
		obs_source_video_render(src);
		gs_projection_pop();
		gs_viewport_pop();
	}

	HdmiRouter *router;
	const QString screenName;
	obs_display_t *display = nullptr;
	std::mutex mutex;
	OBSSource scene;
};

QString HdmiRouter::screenKey(QScreen *screen)
{
	/* Di Mac, dua layar bermerek sama punya nama yang sama. Yang kedua diberi nomor. */
	static const char *PROP = "elQurraKey";
	const auto screens = QGuiApplication::screens();
	for (QScreen *s : screens) {
		if (s->property(PROP).isValid())
			continue;
		QString key = s->name();
		const auto taken = [&screens](const QString &k) {
			return std::any_of(screens.begin(), screens.end(),
					   [&k](QScreen *o) { return o->property(PROP).toString() == k; });
		};
		for (int n = 2; taken(key); n++)
			key = QString("%1 #%2").arg(s->name()).arg(n);
		s->setProperty(PROP, key);
	}
	const QVariant key = screen->property(PROP);
	return key.isValid() ? key.toString() : screen->name();
}

HdmiRouter::HdmiRouter(QObject *parent) : QObject(parent)
{
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *gone) {
		const QString name = screenKey(gone);
		if (isOpen(name)) {
			close(name);
			emit screenLost(name);
		}
	});
}

HdmiRouter::~HdmiRouter()
{
	shutdown();
}

bool HdmiRouter::isOpen(const QString &screenName) const
{
	return !windows.value(screenName).isNull();
}

bool HdmiRouter::open(QScreen *screen, const QString &sceneUuid)
{
	OBSSourceAutoRelease scene = obs_get_source_by_uuid(sceneUuid.toUtf8().constData());
	if (!scene || !screen)
		return false;

	const QString name = screenKey(screen);
	if (isOpen(name))
		return setScene(name, sceneUuid);

	auto *w = new OutputWindow(this, name);
	w->setScreen(screen);
	w->setGeometry(screen->geometry());
#ifdef __APPLE__
	/* Bukan layar penuh bawaan macOS: itu memindahkan jendela ke Space sendiri dengan animasi,
	 * dan bisa menghitamkan layar lain. */
	w->show();
	coverScreen(w->winId());
#else
	w->showFullScreen();
#endif
	if (!w->createDisplay()) {
		delete w;
		emit changed();
		return false;
	}
	w->setScene(scene);
	windows.insert(name, w);
	blog(LOG_INFO, "[el-qurra-studio] output on %s (%dx%d)", name.toUtf8().constData(),
	     screen->geometry().width(), screen->geometry().height());
	emit changed();
	return true;
}

bool HdmiRouter::setScene(const QString &screenName, const QString &sceneUuid)
{
	OBSSourceAutoRelease scene = obs_get_source_by_uuid(sceneUuid.toUtf8().constData());
	QPointer<OutputWindow> w = windows.value(screenName);
	if (!w || !scene)
		return false;
	w->setScene(scene);
	return true;
}

void HdmiRouter::close(const QString &screenName)
{
	QPointer<OutputWindow> w = windows.take(screenName);
	if (!w)
		return;
	w->hide();
	w->deleteLater();
	blog(LOG_INFO, "[el-qurra-studio] output on %s closed", screenName.toUtf8().constData());
	emit changed();
}

void HdmiRouter::closeAll()
{
	const QStringList names = windows.keys();
	for (const QString &name : names)
		close(name);
}

void HdmiRouter::shutdown()
{
	const QList<QPointer<OutputWindow>> list = windows.values();
	windows.clear();
	for (const auto &w : list)
		delete w.data();
}
