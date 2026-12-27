#include "html_widget.hpp"

#include <algorithm>
#include <cmath>

#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>

#include <litehtml.h>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#	define LITEHTML_QT_EVENT_POS(e) ((e)->position().toPoint())
#else
#	define LITEHTML_QT_EVENT_POS(e) ((e)->pos())
#endif

LiteHtmlWidget::LiteHtmlWidget(QWidget* parent)
	: QAbstractScrollArea(parent)
{
	setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	setFocusPolicy(Qt::StrongFocus);
	// No sunken frame around the document, like a browser viewport.
	setFrameShape(QFrame::NoFrame);

	// The document paints the whole viewport itself.
	viewport()->setAutoFillBackground(false);
	viewport()->setMouseTracking(true);
	// QAbstractScrollArea does not forward QEvent::Leave from the viewport,
	// so watch for it to reset the hover state and cursor.
	viewport()->installEventFilter(this);

	m_container.setParent(this);

	connect(&m_container, &QDocumentContainer::linkClicked, this,
		[this](const QString& url) { emit linkClicked(QUrl(url)); });
	connect(&m_container, &QDocumentContainer::linkHovered,
		this, &LiteHtmlWidget::linkHovered);
	connect(&m_container, &QDocumentContainer::titleChanged,
		this, &LiteHtmlWidget::titleChanged);
	connect(&m_container, &QDocumentContainer::cursorChanged, this,
		[this](Qt::CursorShape shape) { viewport()->setCursor(shape); });
	// A remote image arrived: its size may affect the layout, so re-render.
	connect(&m_container, &QDocumentContainer::redrawRequested, this, [this]
	{
		relayout();
	});
}

LiteHtmlWidget::~LiteHtmlWidget() = default;

void LiteHtmlWidget::setHtml(const QString& html, const QUrl& baseUrl)
{
	m_baseUrl = baseUrl;
	m_container.set_base_url(baseUrl.toString().toUtf8().constData());

	const std::string text = html.toStdString();
	m_doc = litehtml::document::createFromString(litehtml::estring(text), &m_container);

	horizontalScrollBar()->setValue(0);
	verticalScrollBar()->setValue(0);
	relayout();
}

void LiteHtmlWidget::addStylesheet(const QString& css, const QUrl& baseUrl)
{
	if (!m_doc)
		return;

	const QByteArray utf8 = css.toUtf8();
	const QByteArray url = baseUrl.toString().toUtf8();
	m_doc->add_stylesheet(utf8.constData(), url.constData(), "all");
	relayout();
}

void LiteHtmlWidget::setBaseUrl(const QUrl& baseUrl)
{
	m_baseUrl = baseUrl;
	m_container.set_base_url(baseUrl.toString().toUtf8().constData());
}

bool LiteHtmlWidget::eventFilter(QObject* object, QEvent* event)
{
	if (object == viewport() && event->type() == QEvent::Leave)
		handleMouseLeave(event);
	return QAbstractScrollArea::eventFilter(object, event);
}

void LiteHtmlWidget::paintEvent(QPaintEvent*)
{
	// All viewport painting is done from the scroll area's paintEvent; the
	// painter must operate on the viewport widget (see QAbstractScrollArea).
	QPainter painter(viewport());
	paintDocument(painter);
}

void LiteHtmlWidget::paintDocument(QPainter& painter)
{
	const QSize size = viewport()->size();
	painter.fillRect(QRect(QPoint(0, 0), size), Qt::white);

	if (!m_doc)
		return;

	const int scrollX = horizontalScrollBar()->value();
	const int scrollY = verticalScrollBar()->value();

	// The clip is expressed in document coordinates.
	litehtml::position clip(scrollX, scrollY, scrollX + size.width(), scrollY + size.height());
	m_doc->draw(reinterpret_cast<litehtml::uint_ptr>(&painter), -scrollX, -scrollY, &clip);

	// position:fixed elements are rendered in viewport coordinates, so they
	// must be drawn separately with a zero offset.
	litehtml::position::vector fixedBoxes;
	m_doc->get_fixed_boxes(fixedBoxes);
	if (!fixedBoxes.empty())
	{
		m_doc->render(m_layoutWidth, litehtml::render_fixed_only);
		for (const auto& box : fixedBoxes)
			m_doc->draw(reinterpret_cast<litehtml::uint_ptr>(&painter), 0, 0, &box);
	}
}

void LiteHtmlWidget::relayout()
{
	if (!m_doc)
		return;

	const QSize size = viewport()->size();
	m_container.set_viewport_size(size.width(), size.height());
	m_doc->media_changed();
	m_layoutWidth = size.width();
	m_doc->render(m_layoutWidth);
	updateScrollBars();
	viewport()->update();
}

void LiteHtmlWidget::updateScrollBars()
{
	if (!m_doc)
		return;

	const int viewWidth = viewport()->width();
	const int viewHeight = viewport()->height();
	const int contentWidth = std::max(0, static_cast<int>(std::round(m_doc->width())));
	const int contentHeight = std::max(0, static_cast<int>(std::round(m_doc->height())));

	QScrollBar* vertical = verticalScrollBar();
	vertical->setPageStep(std::max(1, viewHeight));
	vertical->setRange(0, std::max(0, contentHeight - viewHeight));

	QScrollBar* horizontal = horizontalScrollBar();
	horizontal->setPageStep(std::max(1, viewWidth));
	horizontal->setRange(0, std::max(0, contentWidth - viewWidth));
}

QPoint LiteHtmlWidget::contentPos(const QPoint& viewportPos) const
{
	return QPoint(viewportPos.x() + horizontalScrollBar()->value(),
		viewportPos.y() + verticalScrollBar()->value());
}

void LiteHtmlWidget::resizeEvent(QResizeEvent* event)
{
	QAbstractScrollArea::resizeEvent(event);
	relayout();
}

void LiteHtmlWidget::scrollContentsBy(int /*dx*/, int /*dy*/)
{
	viewport()->update();
	refreshHover();
}

void LiteHtmlWidget::keyPressEvent(QKeyEvent* event)
{
	QScrollBar* vertical = verticalScrollBar();
	QScrollBar* horizontal = horizontalScrollBar();

	switch (event->key())
	{
	case Qt::Key_PageUp:   vertical->setValue(vertical->value() - vertical->pageStep()); break;
	case Qt::Key_PageDown: vertical->setValue(vertical->value() + vertical->pageStep()); break;
	case Qt::Key_Home:     vertical->setValue(vertical->minimum()); break;
	case Qt::Key_End:      vertical->setValue(vertical->maximum()); break;
	case Qt::Key_Up:       vertical->setValue(vertical->value() - vertical->singleStep()); break;
	case Qt::Key_Down:     vertical->setValue(vertical->value() + vertical->singleStep()); break;
	case Qt::Key_Left:     horizontal->setValue(horizontal->value() - horizontal->singleStep()); break;
	case Qt::Key_Right:    horizontal->setValue(horizontal->value() + horizontal->singleStep()); break;
	default:
		QAbstractScrollArea::keyPressEvent(event);
		return;
	}
	event->accept();
}

void LiteHtmlWidget::refreshHover()
{
	if (!m_doc)
		return;

	const QPoint viewportPos = viewport()->mapFromGlobal(QCursor::pos());
	if (!viewport()->rect().contains(viewportPos))
		return;

	const QPoint pos = contentPos(viewportPos);
	litehtml::position::vector redrawBoxes;
	if (m_doc->on_mouse_over(pos.x(), pos.y(), pos.x(), pos.y(), redrawBoxes))
		viewport()->update();
}

// The mouse handlers below receive the viewport's events, remapped by
// QAbstractScrollArea, and their coordinates are viewport-local.

void LiteHtmlWidget::handleMouseMove(QMouseEvent* event)
{
	if (!m_doc)
		return;

	const QPoint pos = contentPos(LITEHTML_QT_EVENT_POS(event));
	litehtml::position::vector redrawBoxes;
	if (m_doc->on_mouse_over(pos.x(), pos.y(), pos.x(), pos.y(), redrawBoxes))
		viewport()->update();
	event->accept();
}

void LiteHtmlWidget::handleMousePress(QMouseEvent* event)
{
	if (!m_doc || event->button() != Qt::LeftButton)
		return;

	const QPoint pos = contentPos(LITEHTML_QT_EVENT_POS(event));
	litehtml::position::vector redrawBoxes;
	if (m_doc->on_lbutton_down(pos.x(), pos.y(), pos.x(), pos.y(), redrawBoxes))
		viewport()->update();
	event->accept();
}

void LiteHtmlWidget::handleMouseRelease(QMouseEvent* event)
{
	if (!m_doc || event->button() != Qt::LeftButton)
		return;

	const QPoint pos = contentPos(LITEHTML_QT_EVENT_POS(event));
	litehtml::position::vector redrawBoxes;
	if (m_doc->on_lbutton_up(pos.x(), pos.y(), pos.x(), pos.y(), redrawBoxes))
		viewport()->update();
	event->accept();
}

void LiteHtmlWidget::handleMouseLeave(QEvent* event)
{
	if (!m_doc)
		return;

	litehtml::position::vector redrawBoxes;
	if (m_doc->on_mouse_leave(redrawBoxes))
		viewport()->update();
	viewport()->unsetCursor();
	event->accept();
}
