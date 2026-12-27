// Feature test: file/data CSS, data: images, remote images, tall-content scroll.
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QScrollBar>
#include <cstdio>
#include "html_widget.hpp"

static int failures = 0;
#define CHECK(cond, msg) do { \
	if (!(cond)) { printf("FAIL: %s\n", msg); ++failures; } \
	else { printf("ok: %s\n", msg); } } while (0)

static bool containsColor(const QImage& img, int r, int g, int b, int tol = 40)
{
	for (int y = 0; y < img.height(); y += 2)
		for (int x = 0; x < img.width(); x += 2)
		{
			const QColor c = img.pixelColor(x, y);
			if (abs(c.red() - r) < tol && abs(c.green() - g) < tol && abs(c.blue() - b) < tol)
				return true;
		}
	return false;
}

int main(int argc, char** argv)
{
	QApplication app(argc, argv);

	if (argc < 3)
	{
		fprintf(stderr, "usage: feature_test <page.html> <remote-url>\n");
		return 2;
	}

	QFile f(argv[1]);
	if (!f.open(QIODevice::ReadOnly))
		return 1;
	QString html = QString::fromUtf8(f.readAll());
	html.replace(QLatin1String("REMOTE_URL"), QLatin1String(argv[2]));

	LiteHtmlWidget w;
	w.resize(800, 600);

	// Remote images disabled by default: no green pixels expected.
	w.setHtml(html, QUrl::fromLocalFile(f.fileName()));
	w.show();
	QApplication::processEvents();

	CHECK(w.document()->height() > 600, "tall page produces scrollable height");
	printf("  doc height: %g\n", w.document()->height());

	QImage grab = w.grab().toImage();
	CHECK(containsColor(grab, 255, 0, 0, 40), "data: image rendered (red bar)");
	CHECK(containsColor(grab, 142, 68, 173, 40), "external file css applied (purple text)");
	CHECK(containsColor(grab, 39, 174, 96, 30), "data: css applied (green text)");
	CHECK(!containsColor(grab, 0, 255, 0, 10), "remote image NOT loaded when disabled");

	// Enable remote images and reload; wait for the fetch + redraw.
	bool redrawn = false;
	QObject::connect(&w.container(), &QDocumentContainer::redrawRequested,
		[&] { redrawn = true; });
	w.container().set_load_remote_images(true);
	w.setHtml(html, QUrl::fromLocalFile(f.fileName()));
	w.show();
	QApplication::processEvents();

	QElapsedTimer timer;
	timer.start();
	while (!redrawn && timer.elapsed() < 5000)
		QApplication::processEvents(QEventLoop::AllEvents, 50);

	QImage remote = w.grab().toImage();
	CHECK(redrawn, "remote image load emitted redrawRequested");
	CHECK(containsColor(remote, 0, 255, 0, 10), "remote image rendered after fetch");

	// Scrolling: content must move while the fixed banner stays pinned.
	w.verticalScrollBar()->setValue(200);
	QApplication::processEvents();
	QImage scrolled = w.grab().toImage();

	// Compare the mid-page band: it must differ between the two grabs.
	bool contentMoved = false;
	for (int y = 300; y < 500 && !contentMoved; y += 4)
		for (int x = 50; x < 750 && !contentMoved; x += 4)
			if (scrolled.pixelColor(x, y) != remote.pixelColor(x, y))
				contentMoved = true;
	CHECK(contentMoved, "content scrolled up (pixels changed below banner)");

	const QColor banner = scrolled.pixelColor(400, 10);
	CHECK(abs(banner.red() - 0x2c) < 15 && abs(banner.green() - 0x3e) < 15
		&& abs(banner.blue() - 0x50) < 20, "fixed banner stays pinned while scrolling");

	printf(failures ? "RESULT: %d failure(s)\n" : "RESULT: all passed\n", failures);
	return failures ? 1 : 0;
}
