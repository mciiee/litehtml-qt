#ifndef LITEHTML_QT_WIDGET_HPP
#define LITEHTML_QT_WIDGET_HPP

#include <memory>

#include <QAbstractScrollArea>
#include <QUrl>

#include <litehtml/document.h>

#include "litehtml.hpp"

class QMouseEvent;
class QPainter;

// A scrollable widget that renders an HTML document with litehtml through the
// Qt QDocumentContainer backend.
//
// Typical usage:
//
//     LiteHtmlWidget* view = new LiteHtmlWidget(parent);
//     view->setHtml(html, QUrl("file:///path/to/document.html"));
//     connect(view, &LiteHtmlWidget::linkClicked,
//             [](const QUrl& url) { QDesktopServices::openUrl(url); });
//
// The widget renders the whole document and scrolls it via its scroll bars
// (CSS position:fixed elements stay pinned to the viewport). Mouse tracking
// updates :hover styles, CSS cursors and delivers linkClicked() for anchors.
class LiteHtmlWidget : public QAbstractScrollArea
{
	Q_OBJECT

public:
	explicit LiteHtmlWidget(QWidget* parent = nullptr);
	~LiteHtmlWidget() override;

	// Loads an HTML document. baseUrl is used to resolve relative links and
	// resource URLs; pass the document's own URL (e.g. QUrl::fromLocalFile).
	void setHtml(const QString& html, const QUrl& baseUrl = QUrl());

	// Appends an author stylesheet to the current document and re-renders.
	void addStylesheet(const QString& css, const QUrl& baseUrl = QUrl());

	// Changes the base URL used to resolve relative references.
	void setBaseUrl(const QUrl& baseUrl);
	QUrl baseUrl() const { return m_baseUrl; }

	litehtml::document::ptr document() const { return m_doc; }
	QDocumentContainer& container() { return m_container; }
	const QDocumentContainer& container() const { return m_container; }

	QSize sizeHint() const override { return QSize(640, 480); }

signals:
	// An anchor was clicked (resolved absolute URL).
	void linkClicked(const QUrl& url);
	// The mouse moved onto or off a link (empty string when it left).
	void linkHovered(const QString& url);
	// The document <title> changed.
	void titleChanged(const QString& title);

protected:
	void resizeEvent(QResizeEvent* event) override;
	void scrollContentsBy(int dx, int dy) override;
	void keyPressEvent(QKeyEvent* event) override;
	// Viewport painting and viewport mouse events are remapped by
	// QAbstractScrollArea to these handlers.
	void paintEvent(QPaintEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override { handleMouseMove(event); }
	void mousePressEvent(QMouseEvent* event) override { handleMousePress(event); }
	void mouseReleaseEvent(QMouseEvent* event) override { handleMouseRelease(event); }
	bool eventFilter(QObject* object, QEvent* event) override;

private:
	void paintDocument(QPainter& painter);
	void relayout();
	void updateScrollBars();
	QPoint contentPos(const QPoint& viewportPos) const;
	void refreshHover();
	void handleMouseMove(QMouseEvent* event);
	void handleMousePress(QMouseEvent* event);
	void handleMouseRelease(QMouseEvent* event);
	void handleMouseLeave(QEvent* event);

	QDocumentContainer m_container;
	litehtml::document::ptr m_doc;
	QUrl m_baseUrl;
	int m_layoutWidth = 0;
};

#endif
