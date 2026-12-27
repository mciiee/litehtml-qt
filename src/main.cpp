#include <QApplication>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QUrl>

#include "html_widget.hpp"

namespace
{

const char* kSampleHtml = R"HTML(
<!DOCTYPE html>
<html>
<head>
<title>litehtml-qt demo</title>
<style>
  body { font-family: sans-serif; color: #333; margin: 0; padding: 56px 24px 24px 24px; }
  h1 { color: #c0392b; border-bottom: 2px solid #ecf0f1; }
  h2 { color: #2980b9; }
  a { color: #1a73e8; text-decoration: underline; cursor: pointer; }
  code { font-family: monospace; background: #f4f6f7; padding: 1px 4px; }
  .box {
    background: linear-gradient(135deg, #fdfbfb, #ebedee);
    border: 1px solid #ccc;
    border-radius: 8px;
    padding: 12px 16px;
  }
  .banner {
    position: fixed; top: 0; left: 0; right: 0; height: 40px;
    background: #2c3e50; color: #ecf0f1;
    font-weight: bold; padding: 8px 16px;
  }
  .chip {
    background: #eaf2fd; border: 1px solid #c9dcf5; border-radius: 10px;
    padding: 2px 8px; margin: 4px;
  }
  ul { list-style-type: disc; }
  ol { list-style-type: decimal; }
  table { border-collapse: collapse; width: 100%; }
  td, th { border: 1px solid #bbb; padding: 4px 8px; }
  th { background: #f4f6f7; }
  .note { border-left: 3px solid #2980b9; background: #f0f7fd; padding: 8px 12px; }
</style>
</head>
<body>
  <div class="banner">litehtml rendered through Qt</div>

  <h1>simpymail &mdash; Qt + litehtml</h1>
  <p>This page is rendered by <b>litehtml</b> through a <i>Qt</i>
     <code>document_container</code> backend. Hover the links, click them,
     scroll the page &mdash; the fixed banner stays pinned.</p>

  <div class="box">
    <h2>Migration checklist</h2>
    <ul>
      <li>create_font / delete_font</li>
      <li>text_width / draw_text</li>
      <li>backgrounds, gradients and borders</li>
      <li>list markers and images</li>
    </ul>
    <p>Embedded image via <code>data:</code> URL:
       <img src="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAYAAACp8Z5+AAAAFUlEQVR4nGP8z8DwnwEJMDGgAcICAIPRAgYCkO9YAAAAAElFTkSuQmCC"
            width="48" height="12" alt="red bar"></p>
  </div>

  <p>Visit <a href="https://github.com/litehtml/litehtml">litehtml on GitHub</a>
     or read the <a href="https://litehtml.com">documentation</a>.</p>

  <div class="note">
    Links are delivered to the application through the
    <code>linkClicked(QUrl)</code> signal; this demo opens them with
    QDesktopServices.
  </div>

  <h2>Inline styling</h2>
  <p>
    <span class="chip">chips</span>
    <span class="chip">render</span>
    <span class="chip">as</span>
    <span class="chip">inline-blocks</span>
  </p>
  <p style="color: #7d3c98; font-weight: bold;">Colored and bold text.</p>

  <table>
    <tr><th>Feature</th><th>Status</th></tr>
    <tr><td>Text layout</td><td>done</td></tr>
    <tr><td>CSS borders</td><td>done</td></tr>
    <tr><td>Gradients</td><td>done</td></tr>
    <tr><td>Fixed positioning</td><td>done</td></tr>
    <tr><td>Remote images</td><td>opt-in</td></tr>
  </table>

  <h2>Scroll test</h2>
  <p>
    Lorem ipsum dolor sit amet, consectetur adipiscing elit. Sed non risus.
    Suspendisse lectus tortor, dignissim sit amet, adipiscing nec, ultricies sed,
    dolor. Cras elementum ultrices diam. Maecenas ligula massa, varius a, semper
    congue, euismod non, mi. Proin porttitor, orci nec nonummy molestie, enim est
    eleifend mi, non fermentum diam nisl sit amet erat. Duis semper. Duis arcu
    massa, scelerisque vitae, consequat in, pretium a, enim. Pellentesque congue.
  </p>
  <p>
    Ut in risus volutpat libero pharetra tempor. Cras vestibulum bibendum augue.
    Praesent egestas leo in pede. Praesent blandit odio eu enim. Pellentesque sed
    dui ut augue blandit sodales. Vestibulum ante ipsum primis in faucibus orci
    luctus et ultrices posuere cubilia Curae; Aliquam nibh. Mauris ac mauris sed
    pede pellentesque fermentum. Maecenas adipiscing ante non diam sodales
    hendrerit.
  </p>
  <p>
    Ut velit mauris, egestas sed, gravida nec, ornare ut, mi. Aenean ut orci vel
    massa suscipit pulvinar. Nulla sollicitudin. Fusce varius, ligula non tempus
    aliquam, nunc turpis ullamcorper nibh, in tempus sapien eros vitae ligula.
    Pellentesque rhoncus nunc et augue. Integer id felis. Curabitur aliquet
    pellentesque diam. Integer quis metus vitae elit lobortis egestas.
  </p>
  <p>
    Sed lobortis, nisl a porta venenatis, metus arcu pulvinar nisl, quis pulvinar
    nisl tellus at erat. Vestibulum gravida ultricies ligula sed congue. Integer
    porttitor porta lorem, eu volutpat velit sodales ac. In hac habitasse platea
    dictumst. Nunc cursus porta mauris, in mattis ligula laoreet sed. Quisque
    massa turpis, hendrerit sed sapien a, feugiat bibendum metus.
  </p>
  <ol>
    <li>Item the first</li>
    <li>Item the second</li>
    <li>Item the third</li>
  </ol>
</body>
</html>
)HTML";

} // namespace

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("litehtml-qt-demo"));

	QCommandLineParser parser;
	parser.setApplicationDescription("Qt + litehtml rendering demo");
	parser.addHelpOption();
	parser.addPositionalArgument("html", "HTML file to display (default: built-in sample)");
	QCommandLineOption screenshotOption(QStringList() << "s" << "screenshot",
		"Render the page to <file> and exit (works headless with the offscreen platform).",
		"file");
	parser.addOption(screenshotOption);
	parser.process(app);

	QString html = QString::fromUtf8(kSampleHtml);
	QUrl baseUrl;
	if (!parser.positionalArguments().isEmpty())
	{
		const QString path = parser.positionalArguments().first();
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			qWarning("cannot open %s", qPrintable(path));
			return 1;
		}
		html = QString::fromUtf8(file.readAll());
		baseUrl = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
	}

	LiteHtmlWidget widget;
	widget.resize(800, 600);
	widget.setHtml(html, baseUrl);

	QObject::connect(&widget, &LiteHtmlWidget::titleChanged, &widget,
		[&widget](const QString& title)
		{
			if (!title.isEmpty())
				widget.setWindowTitle(title);
		});
	QObject::connect(&widget, &LiteHtmlWidget::linkClicked,
		[](const QUrl& url)
		{
			if (url.isValid() && !url.scheme().isEmpty() && url.scheme() != QLatin1String("about"))
				QDesktopServices::openUrl(url);
		});

	if (parser.isSet(screenshotOption))
	{
		// Force a full layout pass before grabbing off-screen.
		widget.show();
		QApplication::processEvents();

		const QImage image = widget.grab().toImage();
		if (!image.save(parser.value(screenshotOption)))
		{
			qWarning("cannot save screenshot to %s", qPrintable(parser.value(screenshotOption)));
			return 1;
		}
		return 0;
	}

	widget.show();
	return app.exec();
}
