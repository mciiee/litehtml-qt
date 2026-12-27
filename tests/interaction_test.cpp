// Interaction test: hover cursor, link clicks and scrolling.
#include <QApplication>
#include <QFile>
#include <QMouseEvent>
#include <QScrollBar>
#include <cstdio>
#include "html_widget.hpp"

static int failures = 0;
#define CHECK(cond, msg) do { \
	if (!(cond)) { printf("FAIL: %s\n", msg); ++failures; } \
	else { printf("ok: %s\n", msg); } } while (0)

int main(int argc, char** argv)
{
	QApplication app(argc, argv);

	if (argc < 2)
	{
		fprintf(stderr, "usage: interaction_test <sample.html>\n");
		return 2;
	}

	QFile f(argv[1]);
	if (!f.open(QIODevice::ReadOnly))
		return 1;
	const QString html = QString::fromUtf8(f.readAll());

	LiteHtmlWidget w;
	w.resize(800, 600);
	w.setHtml(html, QUrl::fromLocalFile(f.fileName()));
	w.show();
	QApplication::processEvents();

	QString clicked;
	int clicks = 0;
	QObject::connect(&w, &LiteHtmlWidget::linkClicked,
		[&](const QUrl& url) { clicked = url.toString(); ++clicks; });

	const int docHeight = static_cast<int>(w.document()->height());
	printf("doc height: %d\n", docHeight);

	// The sample page: banner 40px, h1 below, link inside the first <p>.
	// Find the link by scanning for the default link color (#00f).
	QImage grab = w.grab().toImage();
	QPoint linkPos(-1, -1);
	for (int y = 0; y < grab.height() && linkPos.y() < 0; ++y)
		for (int x = 0; x < grab.width(); ++x)
		{
			const QColor c = grab.pixelColor(x, y);
			if (c.red() < 60 && c.green() < 60 && c.blue() > 180)
			{
				linkPos = QPoint(x, y);
				break;
			}
		}
	CHECK(linkPos != QPoint(-1, -1), "found link pixels in rendered page");

	// Hover: cursor should become a pointing hand.
	QMouseEvent move(QEvent::MouseMove, QPointF(linkPos), QPointF(linkPos),
		Qt::NoButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(w.viewport(), &move);
	CHECK(w.viewport()->cursor().shape() == Qt::PointingHandCursor,
		"hover over link sets pointing-hand cursor");

	// Click: linkClicked must fire with the resolved URL.
	QMouseEvent press(QEvent::MouseButtonPress, QPointF(linkPos), QPointF(linkPos),
		Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
	QMouseEvent release(QEvent::MouseButtonRelease, QPointF(linkPos), QPointF(linkPos),
		Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(w.viewport(), &press);
	QApplication::sendEvent(w.viewport(), &release);
	CHECK(clicks == 1, "click on link emitted linkClicked once");
	CHECK(clicked == "https://example.com", "clicked URL resolved correctly");
	printf("  clicked: %s\n", qPrintable(clicked));

	// Scrolling: move down; the fixed banner must stay at the top.
	w.verticalScrollBar()->setValue(100);
	QApplication::processEvents();
	QImage scrolled = w.grab().toImage();
	QColor bannerAfterScroll = scrolled.pixelColor(400, 10);
	CHECK(abs(bannerAfterScroll.red() - 0x2c) < 15 && abs(bannerAfterScroll.green() - 0x3e) < 15
		&& abs(bannerAfterScroll.blue() - 0x50) < 20, "fixed banner stays pinned after scrolling");
	printf("  banner after scroll: %d,%d,%d\n", bannerAfterScroll.red(),
		bannerAfterScroll.green(), bannerAfterScroll.blue());

	printf(failures ? "RESULT: %d failure(s)\n" : "RESULT: all passed\n", failures);
	return failures ? 1 : 0;
}
