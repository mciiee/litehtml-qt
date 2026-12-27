# litehtml-qt

Qt bindings for [litehtml](https://github.com/litehtml/litehtml) — a lightweight
HTML/CSS rendering engine. This project provides the two pieces needed to embed
litehtml in a Qt application:

- **`QDocumentContainer`** — a Qt implementation of `litehtml::document_container`, the callback interface litehtml uses for text measurement/drawing, fonts, images, backgrounds, gradients and borders. Fonts are handled with `QFont`, drawing with `QPainter`, and images with `QImage`.
- **`LiteHtmlWidget`** — a ready-to-use `QAbstractScrollArea` subclass that renders an HTML document, scrolls it (with CSS `position: fixed` elements staying pinned), tracks `:hover` styles and CSS cursors, and reports link clicks through a Qt signal.

The vendored `lib/litehtml` directory contains the upstream litehtml source
(with its bundled gumbo HTML parser), built as part of the same CMake project.

## Features

- Full text layout: `create_font` / `delete_font`, `text_width`, `draw_text` (font families, weights, italic, under/overline, strike-through)
- Backgrounds: solid fills, linear/radial/conic gradients, background images with `repeat` / `no-repeat` and per-corner border radius clipping
- CSS borders (solid/dotted/dashed/double) with rounded corners
- List markers (disc/circle/square and marker images)
- Images from local files, relative paths and embedded `data:` URLs; http(s) images are fetched asynchronously with `QNetworkAccessManager` when enabled (see [Remote images](#remote-images))
- External stylesheets via `<link rel="stylesheet">` and `@import` (local files and `data:` URLs)
- Scrolling with keyboard, wheel and scroll bars; `position: fixed` elements stay pinned to the viewport
- Mouse interaction: `:hover` styles, CSS cursors (pointer, text, resize, ...), anchor clicks delivered via `linkClicked(QUrl)`
- Document `<title>` delivered via `titleChanged(QString)`

## Requirements

- CMake >= 3.16
- A C++17 compiler
- Qt 5.15 or Qt 6 (Core, Gui, Widgets, Network)

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

This builds the static library `litehtml-qt` and the demo application
`litehtml-qt-demo`. Options:

| Option                      | Default | Description                          |
| --------------------------- | ------- | ------------------------------------ |
| `LITEHTML_QT_BUILD_DEMO`    | `ON`    | Build the demo application           |
| `LITEHTML_QT_BUILD_TESTS`   | `ON`    | Build and register the headless tests |

Run the demo, optionally with your own HTML file:

```sh
./build/litehtml-qt-demo [file.html]
```

The demo opens links in the system browser. A headless render check is
available (useful on servers/CI):

```sh
QT_QPA_PLATFORM=offscreen ./build/litehtml-qt-demo --screenshot page.png
```

## Usage

```cpp
#include <QApplication>
#include <QDesktopServices>
#include "html_widget.hpp"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    LiteHtmlWidget view;
    view.resize(800, 600);
    view.setHtml("<h1>Hello</h1><a href='https://example.com'>link</a>",
                 QUrl::fromLocalFile("/path/to/document.html"));

    QObject::connect(&view, &LiteHtmlWidget::linkClicked,
                     [](const QUrl& url) { QDesktopServices::openUrl(url); });
    QObject::connect(&view, &LiteHtmlWidget::titleChanged,
                     [&view](const QString& t) { view.setWindowTitle(t); });

    view.show();
    return app.exec();
}
```

The base URL passed to `setHtml()` is used to resolve relative links,
stylesheets and image sources, so pass the document's own URL.

### Remote images

http(s) images are **disabled by default** because they can leak the viewer's
IP address (e.g. tracking pixels in HTML mail). Enable them explicitly, then
reload the document:

```cpp
view.container().set_load_remote_images(true);
view.setHtml(html, baseUrl);
```

When a remote image arrives the widget re-renders automatically
(`QDocumentContainer::redrawRequested()`).

### Container configuration

`QDocumentContainer` (available via `LiteHtmlWidget::container()`) also exposes:

```cpp
container().set_screen_dpi(96);                // pt→px conversion factor
container().set_default_font_size(16);         // pixels, used when CSS has none
container().set_default_font_name("Sans Serif");
```

### Adding stylesheets

```cpp
view.addStylesheet("h1 { color: green; }", baseUrl);
```

## Tests

Headless tests run on the offscreen platform and are registered with CTest:

```sh
cd build && ctest --output-on-failure
```

- `render-direct` — paints a document straight to a `QImage` through the container, verifying text, colors, borders and `data:` images.
- `interaction-test` — hover cursor changes, link click signal with resolved URL, and fixed-banner scrolling.
- `feature-test` — tall-page scrolling, `data:` images, external file CSS, `data:` CSS and remote HTTP images (served by a local HTTP server).

## Architecture notes

`QDocumentContainer` receives the document's drawing through a `QPainter*`
passed as litehtml's opaque `hdc` handle. Fonts and images are cached by the
container so the handles it hands back to litehtml stay valid until
`delete_font()` is called.

`LiteHtmlWidget` paints the whole viewport on every scroll step and draws
`position: fixed` boxes in a separate pass with zero offset, so fixed headers
stay pinned. Mouse events arriving at the viewport are remapped by
`QAbstractScrollArea` to the widget's own `mouse*Event` handlers (see the
`QAbstractScrollArea` documentation); a small event filter additionally
watches for `QEvent::Leave` to reset hover state and the cursor.

## Limitations

- No HTML form controls or JavaScript (litehtml is a rendering engine).
- Nested scrollable elements (`overflow: scroll`) are not scrolled independently; the whole page scrolls.
- Remote stylesheets (`<link rel="stylesheet" href="https://...">`) are not fetched; only local files and `data:` URLs are supported for CSS imports.
- `background-attachment: fixed` is treated as `scroll`.

## License
See [LICENSE](LICENSE)
