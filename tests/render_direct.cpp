// Minimal render test: paints a litehtml document directly to a QImage
// without any widget, so container drawing can be verified in isolation.
#include <QApplication>
#include <QImage>
#include <QPainter>

#include <litehtml.h>

#include "litehtml.hpp"

int main(int argc, char** argv)
{
	QApplication app(argc, argv);

	const char* html = R"HTML(
<html><head><style>
body { margin: 20px; color: #333; }
h1 { color: #c0392b; }
.box { background: #eaf2fd; border: 2px solid #c0392b; border-radius: 8px; padding: 10px; }
</style></head><body>
<h1>Hello Qt</h1>
<p>Some text with <b>bold</b> and <a href="https://example.com">a link</a>.</p>
<div class="box">Rounded box with border</div>
<p>data image: <img src="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==" width="64" height="16"></p>
</body></html>
)HTML";

	QDocumentContainer container;
	container.set_viewport_size(800, 600);

	litehtml::document::ptr doc =
		litehtml::document::createFromString(litehtml::estring(html), &container);
	doc->media_changed();
	doc->render(800);

	printf("doc size: %g x %g\n", doc->width(), doc->height());

	QImage image(800, 600, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::white);
	QPainter painter(&image);
	litehtml::position clip(0, 0, 800, 600);
	doc->draw(reinterpret_cast<litehtml::uint_ptr>(&painter), 0, 0, &clip);
	painter.end();

	image.save(argv[1]);
	return 0;
}
