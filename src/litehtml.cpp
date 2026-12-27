#include "litehtml.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <string_view>

#include <QBrush>
#include <QConicalGradient>
#include <QFile>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QScreen>
#include <QUrl>

namespace
{

QColor to_qcolor(const litehtml::web_color& color)
{
	return QColor(color.red, color.green, color.blue, color.alpha);
}

Qt::PenStyle to_pen_style(litehtml::border_style style)
{
	switch (style)
	{
	case litehtml::border_style_dotted: return Qt::DotLine;
	case litehtml::border_style_dashed: return Qt::DashLine;
	case litehtml::border_style_double: return Qt::SolidLine; // approximate
	case litehtml::border_style_solid:  return Qt::SolidLine;
	default:                            return Qt::NoPen;
	}
}

// Maps the CSS cursor names that litehtml reports to Qt cursor shapes.
Qt::CursorShape cursor_from_name(const std::string& name)
{
	if (name.empty() || name == "auto" || name == "default")
		return Qt::ArrowCursor;
	if (name == "pointer" || name == "hand")
		return Qt::PointingHandCursor;
	if (name == "text" || name == "vertical-text")
		return Qt::IBeamCursor;
	if (name == "crosshair" || name == "cell")
		return Qt::CrossCursor;
	if (name == "wait" || name == "progress")
		return Qt::WaitCursor;
	if (name == "help")
		return Qt::WhatsThisCursor;
	if (name == "not-allowed" || name == "no-drop")
		return Qt::ForbiddenCursor;
	if (name == "move")
		return Qt::SizeAllCursor;
	if (name == "col-resize" || name == "ew-resize")
		return Qt::SplitHCursor;
	if (name == "row-resize" || name == "ns-resize")
		return Qt::SplitVCursor;
	if (name == "n-resize" || name == "s-resize")
		return Qt::SizeVerCursor;
	if (name == "e-resize" || name == "w-resize")
		return Qt::SizeHorCursor;
	if (name == "ne-resize" || name == "sw-resize" || name == "nesw-resize")
		return Qt::SizeBDiagCursor;
	if (name == "nw-resize" || name == "se-resize" || name == "nwse-resize")
		return Qt::SizeFDiagCursor;
	if (name == "grab")
		return Qt::OpenHandCursor;
	if (name == "grabbing")
		return Qt::ClosedHandCursor;
	return Qt::ArrowCursor;
}

// Builds a rounded rectangle path supporting per-corner (possibly asymmetric)
// radii. Coordinates are the outer bounding box.
QPainterPath rounded_rect_path(const QRectF& r, const litehtml::border_radiuses& rad)
{
	QPainterPath path;
	const qreal w = r.width();
	const qreal h = r.height();
	const qreal x = r.x();
	const qreal y = r.y();

	auto cl = [](qreal v, qreal m) { return qMax<qreal>(0.0, qMin(v, m)); };
	const qreal rtlx = cl(rad.top_left_x, w),      rtly = cl(rad.top_left_y, h);
	const qreal rtrx = cl(rad.top_right_x, w),     rtry = cl(rad.top_right_y, h);
	const qreal rbrx = cl(rad.bottom_right_x, w),  rbry = cl(rad.bottom_right_y, h);
	const qreal rblx = cl(rad.bottom_left_x, w),   rbly = cl(rad.bottom_left_y, h);

	path.moveTo(x + rtlx, y);
	path.lineTo(x + w - rtrx, y);
	if (rtrx > 0 || rtry > 0)
		path.arcTo(x + w - 2 * rtrx, y, 2 * rtrx, 2 * rtry, 90, -90);
	else
		path.lineTo(x + w, y);
	path.lineTo(x + w, y + h - rbry);
	if (rbrx > 0 || rbry > 0)
		path.arcTo(x + w - 2 * rbrx, y + h - 2 * rbry, 2 * rbrx, 2 * rbry, 0, -90);
	else
		path.lineTo(x + w, y + h);
	path.lineTo(x + rblx, y + h);
	if (rblx > 0 || rbly > 0)
		path.arcTo(x, y + h - 2 * rbly, 2 * rblx, 2 * rbly, 270, -90);
	else
		path.lineTo(x, y + h);
	path.lineTo(x, y + rtly);
	if (rtlx > 0 || rtly > 0)
		path.arcTo(x, y, 2 * rtlx, 2 * rtly, 180, -90);
	else
		path.lineTo(x, y);
	path.closeSubpath();
	return path;
}

litehtml::border_radiuses inset_radius(const litehtml::border_radiuses& rad, float inset)
{
	litehtml::border_radiuses out = rad;
	auto sub = [&](litehtml::pixel_t& v) { v = std::max(0.0f, v - inset); };
	sub(out.top_left_x);     sub(out.top_left_y);
	sub(out.top_right_x);    sub(out.top_right_y);
	sub(out.bottom_right_x); sub(out.bottom_right_y);
	sub(out.bottom_left_x);  sub(out.bottom_left_y);
	return out;
}

// Decodes a `data:[<mediatype>][;base64],<payload>` URL. Returns std::nullopt
// for anything that is not a data URL.
std::optional<QByteArray> decode_data_url(const std::string& url)
{
	constexpr std::string_view prefix = "data:";
	if (url.compare(0, prefix.size(), prefix) != 0)
		return std::nullopt;

	const size_t comma = url.find(',');
	if (comma == std::string::npos)
		return std::nullopt;

	const std::string meta = url.substr(prefix.size(), comma - prefix.size());
	const std::string payload = url.substr(comma + 1);

	if (meta.find(";base64") != std::string::npos)
		return QByteArray::fromBase64(QByteArray::fromStdString(payload));
	return QByteArray::fromPercentEncoding(QByteArray::fromStdString(payload));
}

} // namespace

QDocumentContainer::QDocumentContainer(QObject* parent)
	: QObject(parent)
	, m_viewport(0, 0, 800, 600)
{
	if (QGuiApplication::instance() != nullptr)
	{
		if (const QScreen* screen = QGuiApplication::primaryScreen())
			m_screen_dpi = screen->logicalDotsPerInch();
	}
	m_default_font_name =
		QFontDatabase::systemFont(QFontDatabase::GeneralFont).family().toStdString();
}

QDocumentContainer::~QDocumentContainer() = default;

std::string QDocumentContainer::resolve_url(const char* src, const char* baseurl) const
{
	if (!src)
		return {};

	const std::string base = (baseurl && *baseurl) ? std::string(baseurl) : m_base_url;
	const QUrl qbase = base.empty() ? QUrl() : QUrl(QString::fromUtf8(base.c_str()));
	return qbase.resolved(QString::fromUtf8(src)).toString().toStdString();
}

void QDocumentContainer::set_viewport_size(int width, int height)
{
	m_viewport.width = width;
	m_viewport.height = height;
}

void QDocumentContainer::set_screen_dpi(int dpi)
{
	if (dpi > 0)
		m_screen_dpi = dpi;
}

void QDocumentContainer::set_default_font_size(int pixel_size)
{
	if (pixel_size > 0)
		m_default_font_size = pixel_size;
}

void QDocumentContainer::set_default_font_name(const std::string& family)
{
	if (!family.empty())
		m_default_font_name = family;
}

void QDocumentContainer::set_load_remote_images(bool enabled)
{
	m_load_remote_images = enabled;
}

litehtml::uint_ptr QDocumentContainer::create_font(const litehtml::font_description& descr,
	const litehtml::document* /*doc*/, litehtml::font_metrics* fm)
{
	QFont::Weight weight = QFont::Normal;
	if (descr.weight >= 800)
		weight = QFont::Black;
	else if (descr.weight >= 700)
		weight = QFont::Bold;
	else if (descr.weight >= 600)
		weight = QFont::DemiBold;
	else if (descr.weight >= 500)
		weight = QFont::Medium;
	else if (descr.weight <= 300)
		weight = QFont::Light;

	// litehtml may pass a comma-separated family list; use the first entry.
	const QString family = QString::fromStdString(
			descr.family.empty() ? m_default_font_name : descr.family)
		.section(QLatin1Char(','), 0, 0).trimmed();

	const int pixel_size = descr.size > 0 ? static_cast<int>(descr.size) : m_default_font_size;

	auto font = std::make_unique<QFont>(family);
	font->setPixelSize(pixel_size);
	font->setWeight(weight);
	font->setItalic(descr.style == litehtml::font_style_italic);
	font->setUnderline((descr.decoration_line & litehtml::text_decoration_line_underline) != 0);
	font->setOverline((descr.decoration_line & litehtml::text_decoration_line_overline) != 0);
	font->setStrikeOut(
		(descr.decoration_line & litehtml::text_decoration_line_line_through) != 0);

	// Fall back to a sensible hint for CSS generic family names.
	const QString lower = family.toLower();
	if (lower == QLatin1String("serif"))
		font->setStyleHint(QFont::Serif);
	else if (lower == QLatin1String("sans-serif"))
		font->setStyleHint(QFont::SansSerif);
	else if (lower == QLatin1String("monospace"))
		font->setStyleHint(QFont::TypeWriter);
	else if (lower == QLatin1String("cursive"))
		font->setStyleHint(QFont::Cursive);
	else if (lower == QLatin1String("fantasy"))
		font->setStyleHint(QFont::Fantasy);

	const litehtml::uint_ptr handle = reinterpret_cast<litehtml::uint_ptr>(font.get());
	m_fonts[handle] = std::move(font);

	if (fm)
	{
		const QFontMetricsF metrics(*m_fonts[handle]);
		fm->font_size = static_cast<litehtml::pixel_t>(pixel_size);
		fm->ascent = static_cast<litehtml::pixel_t>(metrics.ascent());
		fm->descent = static_cast<litehtml::pixel_t>(metrics.descent());
		fm->height = static_cast<litehtml::pixel_t>(metrics.height());
		fm->x_height = static_cast<litehtml::pixel_t>(metrics.xHeight());
		fm->ch_width = static_cast<litehtml::pixel_t>(metrics.horizontalAdvance(QLatin1Char('0')));
		fm->draw_spaces = descr.style == litehtml::font_style_italic ||
			descr.decoration_line != litehtml::text_decoration_line_none;
		fm->sub_shift = pixel_size / 5;
		fm->super_shift = pixel_size / 3;
	}

	return handle;
}

void QDocumentContainer::delete_font(litehtml::uint_ptr hFont)
{
	m_fonts.erase(hFont);
}

litehtml::pixel_t QDocumentContainer::text_width(const char* text, litehtml::uint_ptr hFont)
{
	if (!text)
		return 0;

	const auto it = m_fonts.find(hFont);
	if (it == m_fonts.end() || !it->second)
		return 0;

	const QFontMetricsF metrics(*it->second);
	return static_cast<litehtml::pixel_t>(
		metrics.horizontalAdvance(QString::fromUtf8(text)));
}

void QDocumentContainer::draw_text(litehtml::uint_ptr hdc, const char* text,
	litehtml::uint_ptr hFont, litehtml::web_color color, const litehtml::position& pos)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter || !text)
		return;

	const auto it = m_fonts.find(hFont);
	if (it == m_fonts.end() || !it->second)
		return;

	painter->save();
	apply_clip(painter);

	const QFontMetricsF metrics(*it->second);
	painter->setFont(*it->second);
	painter->setPen(to_qcolor(color));
	// litehtml positions the glyph top at pos.y; Qt draws from the baseline.
	painter->drawText(QPointF(pos.x, pos.y + metrics.ascent()), QString::fromUtf8(text));

	painter->restore();
}

litehtml::pixel_t QDocumentContainer::pt_to_px(float pt) const
{
	return pt * static_cast<float>(m_screen_dpi) / 72.0f;
}

litehtml::pixel_t QDocumentContainer::get_default_font_size() const
{
	return m_default_font_size;
}

const char* QDocumentContainer::get_default_font_name() const
{
	return m_default_font_name.c_str();
}

void QDocumentContainer::draw_list_marker(litehtml::uint_ptr hdc,
	const litehtml::list_marker& marker)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	painter->save();
	apply_clip(painter);

	if (!marker.image.empty())
	{
		const std::string url = resolve_url(marker.image.c_str(), marker.baseurl);
		if (const QImage* img = get_image(url))
			painter->drawImage(QPointF(marker.pos.x, marker.pos.y), *img);
	}
	else
	{
		litehtml::pixel_t top_margin = marker.pos.height / 3;
		if (top_margin < 4)
			top_margin = 0;

		const QRectF rect(marker.pos.x, marker.pos.y + top_margin,
			marker.pos.height - top_margin * 2, marker.pos.height - top_margin * 2);
		const QColor color = to_qcolor(marker.color);

		switch (marker.marker_type)
		{
		case litehtml::list_style_type_circle:
			painter->setPen(QPen(color, 1));
			painter->setBrush(Qt::NoBrush);
			painter->drawEllipse(rect);
			break;
		case litehtml::list_style_type_disc:
			painter->setPen(Qt::NoPen);
			painter->setBrush(color);
			painter->drawEllipse(rect);
			break;
		case litehtml::list_style_type_square:
			painter->setPen(Qt::NoPen);
			painter->setBrush(color);
			painter->drawRect(rect);
			break;
		default:
			break;
		}
	}

	painter->restore();
}

void QDocumentContainer::load_image(const char* src, const char* baseurl,
	bool /*redraw_on_ready*/)
{
	const std::string url = resolve_url(src, baseurl);
	if (url.empty())
		return;

	// Local and data: URLs load synchronously; remote ones start a fetch that
	// emits redrawRequested() on completion.
	get_image(url);
}

void QDocumentContainer::get_image_size(const char* src, const char* baseurl, litehtml::size& sz)
{
	const std::string url = resolve_url(src, baseurl);
	if (const QImage* img = get_image(url))
	{
		sz.width = img->width();
		sz.height = img->height();
	}
	else
	{
		sz.width = 0;
		sz.height = 0;
	}
}

void QDocumentContainer::draw_image(litehtml::uint_ptr hdc,
	const litehtml::background_layer& layer, const std::string& url, const std::string& base_url)
{
	if (url.empty() || (layer.clip_box.width == 0 && layer.clip_box.height == 0))
		return;

	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	const std::string img_url = resolve_url(url.c_str(), base_url.c_str());
	const QImage* source = get_image(img_url);
	if (!source || source->isNull())
		return;

	painter->save();
	apply_clip(painter);
	clip_background_layer(painter, layer);

	QImage img = *source;
	const int target_w = static_cast<int>(std::round(layer.origin_box.width));
	const int target_h = static_cast<int>(std::round(layer.origin_box.height));
	if (target_w > 0 && target_h > 0 &&
		(target_w != img.width() || target_h != img.height()))
	{
		img = img.scaled(target_w, target_h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}

	const QRectF clip(layer.clip_box.x, layer.clip_box.y,
		layer.clip_box.width, layer.clip_box.height);
	const QRectF origin(layer.origin_box.x, layer.origin_box.y,
		layer.origin_box.width, layer.origin_box.height);

	switch (layer.repeat)
	{
	case litehtml::background_repeat_no_repeat:
		painter->drawImage(QPointF(origin.x(), origin.y()), img);
		break;
	case litehtml::background_repeat_repeat_x:
	{
		painter->save();
		painter->translate(origin.x(), origin.y());
		QBrush brush(img);
		painter->setBrush(brush);
		painter->setPen(Qt::NoPen);
		painter->drawRect(QRectF(clip.x() - origin.x(), 0, clip.width(), img.height()));
		painter->restore();
		break;
	}
	case litehtml::background_repeat_repeat_y:
	{
		painter->save();
		painter->translate(origin.x(), origin.y());
		QBrush brush(img);
		painter->setBrush(brush);
		painter->setPen(Qt::NoPen);
		painter->drawRect(QRectF(0, clip.y() - origin.y(), img.width(), clip.height()));
		painter->restore();
		break;
	}
	case litehtml::background_repeat_repeat:
	default:
	{
		painter->save();
		painter->translate(origin.x(), origin.y());
		QBrush brush(img);
		painter->setBrush(brush);
		painter->setPen(Qt::NoPen);
		painter->drawRect(QRectF(clip.x() - origin.x(), clip.y() - origin.y(),
			clip.width(), clip.height()));
		painter->restore();
		break;
	}
	}

	painter->restore();
}

void QDocumentContainer::draw_solid_fill(litehtml::uint_ptr hdc,
	const litehtml::background_layer& layer, const litehtml::web_color& color)
{
	if (color.alpha == 0)
		return;

	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	painter->save();
	apply_clip(painter);
	clip_background_layer(painter, layer);

	QRectF rect(layer.clip_box.x, layer.clip_box.y,
		layer.clip_box.width, layer.clip_box.height);
	if (layer.is_root)
	{
		// The root background covers the whole viewport, including the area
		// below short documents.
		rect = QRectF(0, 0, m_viewport.width, m_viewport.height);
	}
	painter->fillRect(rect, to_qcolor(color));

	painter->restore();
}

void QDocumentContainer::draw_linear_gradient(litehtml::uint_ptr hdc,
	const litehtml::background_layer& layer,
	const litehtml::background_layer::linear_gradient& gradient)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	painter->save();
	apply_clip(painter);
	clip_background_layer(painter, layer);

	QLinearGradient g(gradient.start.x, gradient.start.y, gradient.end.x, gradient.end.y);
	for (const auto& stop : gradient.color_points)
		g.setColorAt(stop.offset, to_qcolor(stop.color));

	painter->setPen(Qt::NoPen);
	painter->setBrush(QBrush(g));
	painter->drawRect(QRectF(layer.clip_box.x, layer.clip_box.y,
		layer.clip_box.width, layer.clip_box.height));

	painter->restore();
}

void QDocumentContainer::draw_radial_gradient(litehtml::uint_ptr hdc,
	const litehtml::background_layer& layer,
	const litehtml::background_layer::radial_gradient& gradient)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	painter->save();
	apply_clip(painter);
	clip_background_layer(painter, layer);

	const QPointF center(gradient.position.x, gradient.position.y);
	qreal radius_x = gradient.radius.x;
	if (radius_x <= 0)
		radius_x = 1;
	qreal radius_y = gradient.radius.y;
	if (radius_y <= 0)
		radius_y = radius_x;

	QRadialGradient g(center, radius_x);
	for (const auto& stop : gradient.color_points)
		g.setColorAt(stop.offset, to_qcolor(stop.color));

	QBrush brush(g);
	if (radius_x != radius_y)
	{
		QTransform t;
		t.translate(center.x(), center.y());
		t.scale(1.0, radius_y / radius_x);
		t.translate(-center.x(), -center.y());
		brush.setTransform(t);
	}

	painter->setPen(Qt::NoPen);
	painter->setBrush(brush);
	painter->drawRect(QRectF(layer.clip_box.x, layer.clip_box.y,
		layer.clip_box.width, layer.clip_box.height));

	painter->restore();
}

void QDocumentContainer::draw_conic_gradient(litehtml::uint_ptr hdc,
	const litehtml::background_layer& layer,
	const litehtml::background_layer::conic_gradient& gradient)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	painter->save();
	apply_clip(painter);
	clip_background_layer(painter, layer);

	// litehtml: 0deg at the top, clockwise; Qt: 0deg at 3 o'clock, counter-clockwise.
	const qreal angle = 90.0 - gradient.angle;
	QConicalGradient g(QPointF(gradient.position.x, gradient.position.y), angle);
	for (const auto& stop : gradient.color_points)
		g.setColorAt(stop.offset, to_qcolor(stop.color));

	painter->setPen(Qt::NoPen);
	painter->setBrush(QBrush(g));
	painter->drawRect(QRectF(layer.clip_box.x, layer.clip_box.y,
		layer.clip_box.width, layer.clip_box.height));

	painter->restore();
}

void QDocumentContainer::draw_borders(litehtml::uint_ptr hdc,
	const litehtml::borders& borders, const litehtml::position& draw_pos, bool /*root*/)
{
	auto* painter = reinterpret_cast<QPainter*>(hdc);
	if (!painter)
		return;

	auto visible_width = [](const litehtml::border& b) -> litehtml::pixel_t {
		return (b.width != 0 && b.style > litehtml::border_style_hidden) ? b.width : 0.0f;
	};

	const litehtml::pixel_t wt = visible_width(borders.top);
	const litehtml::pixel_t wb = visible_width(borders.bottom);
	const litehtml::pixel_t wl = visible_width(borders.left);
	const litehtml::pixel_t wr = visible_width(borders.right);
	if (wt == 0 && wb == 0 && wl == 0 && wr == 0)
		return;

	painter->save();
	apply_clip(painter);

	const QRectF box(draw_pos.x, draw_pos.y, draw_pos.width, draw_pos.height);

	auto draw_side = [&](const QRectF& strip, const litehtml::border& bd, litehtml::pixel_t width) {
		const QRectF inset_box = box.adjusted(width / 2, width / 2, -width / 2, -width / 2);
		const QPainterPath path = rounded_rect_path(inset_box, inset_radius(borders.radius, width / 2));
		painter->save();
		painter->setClipRect(strip, Qt::IntersectClip);
		QPen pen(to_qcolor(bd.color), width, to_pen_style(bd.style));
		pen.setJoinStyle(Qt::RoundJoin);
		pen.setCapStyle(Qt::RoundCap);
		painter->setPen(pen);
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(path);
		painter->restore();
	};

	if (wt > 0)
		draw_side(QRectF(box.x(), box.y(), box.width(), wt), borders.top, wt);
	if (wb > 0)
		draw_side(QRectF(box.x(), box.bottom() - wb, box.width(), wb), borders.bottom, wb);
	if (wl > 0)
		draw_side(QRectF(box.x(), box.y(), wl, box.height()), borders.left, wl);
	if (wr > 0)
		draw_side(QRectF(box.right() - wr, box.y(), wr, box.height()), borders.right, wr);

	painter->restore();
}

void QDocumentContainer::set_caption(const char* caption)
{
	const std::string value = caption ? caption : "";
	if (value != m_caption)
	{
		m_caption = value;
		emit titleChanged(QString::fromUtf8(value.c_str()));
	}
}

void QDocumentContainer::set_base_url(const char* base_url)
{
	m_base_url = base_url ? base_url : "";
}

void QDocumentContainer::link(const std::shared_ptr<litehtml::document>& /*doc*/,
	const litehtml::element::ptr& el)
{
	if (!el)
		return;

	const char* href = el->get_attr("href");
	if (!href || !*href)
		return;

	emit linkHovered(QString::fromStdString(resolve_url(href, m_base_url.c_str())));
}

void QDocumentContainer::on_anchor_click(const char* url,
	const litehtml::element::ptr& /*el*/)
{
	if (!url || !*url)
		return;

	emit linkClicked(QString::fromStdString(resolve_url(url, m_base_url.c_str())));
}

void QDocumentContainer::on_mouse_event(const litehtml::element::ptr& /*el*/,
	litehtml::mouse_event /*event*/)
{
}

void QDocumentContainer::set_cursor(const char* cursor)
{
	m_cursor = cursor ? cursor : "";
	const Qt::CursorShape shape = cursor_from_name(m_cursor);
	if (shape != m_cursor_shape)
	{
		m_cursor_shape = shape;
		emit cursorChanged(shape);
	}
}

void QDocumentContainer::transform_text(litehtml::string& text, litehtml::text_transform tt)
{
	if (tt == litehtml::text_transform_none)
		return;

	QString s = QString::fromUtf8(text.data(), static_cast<int>(text.size()));
	switch (tt)
	{
	case litehtml::text_transform_capitalize:
	{
		bool new_word = true;
		for (int i = 0; i < s.size(); ++i)
		{
			if (s.at(i).isSpace())
				new_word = true;
			else if (new_word)
			{
				s[i] = s.at(i).toUpper();
				new_word = false;
			}
		}
		break;
	}
	case litehtml::text_transform_uppercase:
		s = s.toUpper();
		break;
	case litehtml::text_transform_lowercase:
		s = s.toLower();
		break;
	default:
		break;
	}

	const QByteArray utf8 = s.toUtf8();
	text.assign(utf8.constData(), static_cast<size_t>(utf8.size()));
}

void QDocumentContainer::import_css(litehtml::string& text, const litehtml::string& url,
	litehtml::string& baseurl)
{
	text.clear();

	if (auto bytes = decode_data_url(url))
	{
		// Inline stylesheet: baseurl stays that of the importing stylesheet.
		text.assign(bytes->constData(), static_cast<size_t>(bytes->size()));
		return;
	}

	const std::string resolved = resolve_url(url.c_str(), baseurl.c_str());
	const QUrl qurl(QString::fromStdString(resolved));
	if (!qurl.isLocalFile())
		return;

	QFile file(qurl.toLocalFile());
	if (file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		const QByteArray content = file.readAll();
		text.assign(content.constData(), static_cast<size_t>(content.size()));
		// The stylesheet is now relative to its own location.
		baseurl = qurl.toString().toStdString();
	}
}

void QDocumentContainer::set_clip(const litehtml::position& pos,
	const litehtml::border_radiuses& bdr_radius)
{
	clip_box box;
	box.box = pos;
	box.radius = bdr_radius;
	m_clips.push_back(box);
}

void QDocumentContainer::del_clip()
{
	if (!m_clips.empty())
		m_clips.pop_back();
}

void QDocumentContainer::get_viewport(litehtml::position& viewport) const
{
	viewport = m_viewport;
}

litehtml::element::ptr QDocumentContainer::create_element(const char* /*tag_name*/,
	const litehtml::string_map& /*attributes*/, const std::shared_ptr<litehtml::document>& /*doc*/)
{
	return nullptr;
}

void QDocumentContainer::get_media_features(litehtml::media_features& media) const
{
	media.type = litehtml::media_type_screen;
	media.width = m_viewport.width;
	media.height = m_viewport.height;
	media.color = 8;
	media.color_index = 256;
	media.monochrome = 0;
	media.resolution = m_screen_dpi;

	if (QGuiApplication::instance() != nullptr)
	{
		if (const QScreen* screen = QGuiApplication::primaryScreen())
		{
			const qreal dpr = screen->devicePixelRatio();
			media.device_width = static_cast<litehtml::pixel_t>(screen->geometry().width() / dpr);
			media.device_height = static_cast<litehtml::pixel_t>(screen->geometry().height() / dpr);
		}
	}
	else
	{
		media.device_width = m_viewport.width;
		media.device_height = m_viewport.height;
	}
}

void QDocumentContainer::get_language(litehtml::string& language, litehtml::string& culture) const
{
	const QLocale locale = QLocale::system();
	const QString name = locale.name(); // e.g. "en_US"
	const int sep = name.indexOf(QLatin1Char('_'));
	language = (sep >= 0 ? name.left(sep) : name).toStdString();
	culture = name.toStdString();
}

void QDocumentContainer::apply_clip(QPainter* painter) const
{
	for (const auto& clip : m_clips)
	{
		painter->setClipPath(
			rounded_rect_path(QRectF(clip.box.x, clip.box.y, clip.box.width, clip.box.height),
				clip.radius),
			Qt::IntersectClip);
	}
}

void QDocumentContainer::clip_background_layer(QPainter* painter,
	const litehtml::background_layer& layer) const
{
	painter->setClipPath(
		rounded_rect_path(
			QRectF(layer.border_box.x, layer.border_box.y,
				layer.border_box.width, layer.border_box.height),
			layer.border_radius),
		Qt::IntersectClip);
	painter->setClipRect(
		QRectF(layer.clip_box.x, layer.clip_box.y, layer.clip_box.width, layer.clip_box.height),
		Qt::IntersectClip);
}

const QImage* QDocumentContainer::get_image(const std::string& url)
{
	const auto it = m_images.find(url);
	if (it != m_images.end())
		return &it->second;

	// Embedded data: URL — decode synchronously.
	if (auto bytes = decode_data_url(url))
	{
		QImage img;
		if (img.loadFromData(*bytes) && !img.isNull())
		{
			const auto res = m_images.emplace(url, std::move(img));
			return &res.first->second;
		}
		return nullptr;
	}

	const QUrl qurl(QString::fromStdString(url));

	// Remote image — fetched asynchronously when enabled.
	if (qurl.scheme() == QLatin1String("http") || qurl.scheme() == QLatin1String("https"))
	{
		if (m_load_remote_images)
			fetch_remote_image(url);
		return nullptr;
	}

	QString path;
	if (qurl.isLocalFile())
		path = qurl.toLocalFile();
	else if (qurl.scheme().isEmpty() || qurl.scheme() == QLatin1String("file"))
		path = qurl.path();
	else
		return nullptr;

	QImage img;
	if (!img.load(path) || img.isNull())
		return nullptr;

	const auto res = m_images.emplace(url, std::move(img));
	return &res.first->second;
}

void QDocumentContainer::fetch_remote_image(const std::string& url)
{
	if (m_pending_remote.find(url) != m_pending_remote.end())
		return;

	if (!m_nam)
		m_nam = new QNetworkAccessManager(this);

	QNetworkRequest request(QUrl(QString::fromStdString(url)));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);

	QNetworkReply* reply = m_nam->get(request);
	m_pending_remote.insert(url);

	connect(reply, &QNetworkReply::finished, this, [this, reply, url]
	{
		m_pending_remote.erase(url);
		reply->deleteLater();

		if (reply->error() != QNetworkReply::NoError)
			return;

		QImage img;
		if (img.loadFromData(reply->readAll()) && !img.isNull())
		{
			m_images[url] = std::move(img);
			emit redrawRequested();
		}
	});
}
