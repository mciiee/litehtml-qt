#ifndef LITEHTML_QT_CONTAINER_HPP
#define LITEHTML_QT_CONTAINER_HPP

#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <QFont>
#include <QImage>
#include <QObject>

#include <litehtml/document_container.h>

class QNetworkAccessManager;

// Qt implementation of the litehtml::document_container callbacks.
//
// The "hdc" handle that litehtml passes through its draw callbacks is expected
// to be a `QPainter*` reinterpret_cast to litehtml::uint_ptr. Fonts and images
// are cached by the container so that handles handed back to litehtml remain
// valid until delete_font() is called.
//
// Image sources may be local files (file:// or relative paths), embedded
// `data:` URLs, and — when setLoadRemoteImages(true) is set — http(s) URLs
// fetched asynchronously with QNetworkAccessManager. When a remote image
// arrives, redrawRequested() is emitted so the host can re-render.
class QDocumentContainer : public QObject, public litehtml::document_container
{
	Q_OBJECT

public:
	explicit QDocumentContainer(QObject* parent = nullptr);
	~QDocumentContainer() override;

	// Viewport / device configuration.
	void set_viewport_size(int width, int height);
	void set_screen_dpi(int dpi);
	int screen_dpi() const { return m_screen_dpi; }

	void set_default_font_size(int pixel_size);
	int default_font_size() const { return m_default_font_size; }
	void set_default_font_name(const std::string& family);
	const std::string& default_font_name() const { return m_default_font_name; }

	// Whether http(s) images are fetched. Off by default: remote images can
	// leak the viewer's IP address (tracking pixels in HTML mail).
	void set_load_remote_images(bool enabled);
	bool load_remote_images() const { return m_load_remote_images; }

	// --- litehtml::document_container interface ---
	litehtml::uint_ptr create_font(const litehtml::font_description& descr,
		const litehtml::document* doc, litehtml::font_metrics* fm) override;
	void delete_font(litehtml::uint_ptr hFont) override;

	litehtml::pixel_t text_width(const char* text, litehtml::uint_ptr hFont) override;
	void draw_text(litehtml::uint_ptr hdc, const char* text, litehtml::uint_ptr hFont,
		litehtml::web_color color, const litehtml::position& pos) override;

	litehtml::pixel_t pt_to_px(float pt) const override;
	litehtml::pixel_t get_default_font_size() const override;
	const char* get_default_font_name() const override;

	void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker& marker) override;

	void load_image(const char* src, const char* baseurl, bool redraw_on_ready) override;
	void get_image_size(const char* src, const char* baseurl, litehtml::size& sz) override;
	void draw_image(litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
		const std::string& url, const std::string& base_url) override;

	void draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
		const litehtml::web_color& color) override;
	void draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
		const litehtml::background_layer::linear_gradient& gradient) override;
	void draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
		const litehtml::background_layer::radial_gradient& gradient) override;
	void draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer& layer,
		const litehtml::background_layer::conic_gradient& gradient) override;

	void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders& borders,
		const litehtml::position& draw_pos, bool root) override;

	void set_caption(const char* caption) override;
	void set_base_url(const char* base_url) override;
	void link(const std::shared_ptr<litehtml::document>& doc,
		const litehtml::element::ptr& el) override;
	void on_anchor_click(const char* url, const litehtml::element::ptr& el) override;
	void on_mouse_event(const litehtml::element::ptr& el, litehtml::mouse_event event) override;
	void set_cursor(const char* cursor) override;

	void transform_text(litehtml::string& text, litehtml::text_transform tt) override;
	void import_css(litehtml::string& text, const litehtml::string& url,
		litehtml::string& baseurl) override;

	void set_clip(const litehtml::position& pos,
		const litehtml::border_radiuses& bdr_radius) override;
	void del_clip() override;

	void get_viewport(litehtml::position& viewport) const override;
	litehtml::element::ptr create_element(const char* tag_name,
		const litehtml::string_map& attributes,
		const std::shared_ptr<litehtml::document>& doc) override;
	void get_media_features(litehtml::media_features& media) const override;
	void get_language(litehtml::string& language, litehtml::string& culture) const override;

signals:
	// An anchor was clicked; url is resolved against the document base URL.
	void linkClicked(const QString& url);
	// The mouse entered an anchor; url is resolved against the document base URL.
	void linkHovered(const QString& url);
	// The <title> of the document changed.
	void titleChanged(const QString& title);
	// The CSS cursor under the mouse changed.
	void cursorChanged(Qt::CursorShape cursor);
	// A remote image finished loading; the host should re-render.
	void redrawRequested();

private:
	struct clip_box
	{
		litehtml::position box;
		litehtml::border_radiuses radius;
	};

	// Applies every clip pushed by set_clip() to the painter.
	void apply_clip(QPainter* painter) const;
	// Clips the painter to the background layer's border box + clip box.
	void clip_background_layer(QPainter* painter,
		const litehtml::background_layer& layer) const;
	// Returns the image for a resolved URL, loading and caching it on demand.
	// Remote (http/https) URLs start an asynchronous fetch and return nullptr.
	const QImage* get_image(const std::string& url);
	// Starts an asynchronous http(s) fetch if not already pending or cached.
	void fetch_remote_image(const std::string& url);
	// Resolves src against baseurl; when baseurl is empty the document's own
	// base URL (set via set_base_url) is used as the fallback.
	std::string resolve_url(const char* src, const char* baseurl) const;

	std::unordered_map<litehtml::uint_ptr, std::unique_ptr<QFont>> m_fonts;
	std::unordered_map<std::string, QImage> m_images;
	std::vector<clip_box> m_clips;
	std::set<std::string> m_pending_remote;

	QNetworkAccessManager* m_nam = nullptr;

	litehtml::position m_viewport;
	std::string m_caption;
	std::string m_base_url;
	std::string m_cursor;
	std::string m_default_font_name;
	int m_screen_dpi = 96;
	int m_default_font_size = 16;
	bool m_load_remote_images = false;
	Qt::CursorShape m_cursor_shape = Qt::ArrowCursor;
};

#endif
