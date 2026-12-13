// An offscreen contract for the actual BeyGram helper, not the full chat UI.
#include "ui/chat/beygram_chat_chrome.h"
#include "header_fixture_tokens.h"

#include <QtCore/QtGlobal>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>

namespace {

using Ui::BeyGram::ChromeAccent;
using Ui::BeyGram::ChromeGradient;
using Ui::BeyGram::ChromeTint;
using Ui::BeyGram::PaintChatHeaderChrome;
using Ui::BeyGram::PaintChromeAccent;

void require(bool condition, const char *description) {
	if (!condition) {
		std::cerr << "FAIL: " << description << '\n';
		std::exit(EXIT_FAILURE);
	}
}

QImage canvas(qreal scale) {
	auto image = QImage(
		std::ceil(250 * scale), std::ceil(105 * scale),
		QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(scale);
	image.fill(Qt::transparent);
	return image;
}

QColor sample(const QImage &image, qreal x, qreal y) {
	const auto scale = image.devicePixelRatio();
	return image.pixelColor(std::floor(x * scale), std::floor(y * scale));
}

void testSurface(qreal scale, bool atBottom, QColor background) {
	auto image = canvas(scale);
	const auto area = QRect(30, 20, 180, 60);
	auto p = QPainter(&image);
	p.translate(2, 3);
	p.setPen(QPen(Qt::yellow, 3));
	p.setBrush(Qt::red);
	p.setClipRect(QRect(25, 15, 195, 70));
	const auto pen = p.pen();
	const auto brush = p.brush();
	const auto clip = p.clipPath();
	const auto transform = p.transform();
	const auto hints = p.renderHints();
	PaintChromeAccent(p, area, atBottom, background, 10);
	require(p.pen() == pen && p.brush() == brush, "brush and pen preserved");
	require(p.clipPath() == clip && p.transform() == transform, "clip and transform preserved");
	require(p.renderHints() == hints, "render hints preserved");
	p.end();

	const auto y = atBottom ? 75.5 : 25.5;
	const auto expected = ChromeAccent(background);
	const auto center = sample(image, 122.5, y + 3);
	require(center == expected, "opaque jade center at the intended inner edge");
	require(sample(image, 122.5, (atBottom ? 80.5 : 19.5) + 3).alpha() == 0,
		"aura is clipped at the top/bottom edge");
	require(sample(image, 29.5 + 2, y + 3).alpha() == 0,
		"no pixels outside the horizontal surface");

	const auto gradient = ChromeGradient(area, atBottom, background);
	const auto stops = gradient.stops();
	require(stops.size() == 2, "two gradient stops");
	require(stops.front().second == (atBottom ? background : ChromeTint(background)),
		"gradient begins on expected edge");
	require(stops.back().second == (atBottom ? ChromeTint(background) : background),
		"gradient ends on expected edge");
}

double luminance(QColor color) {
	const auto linear = [](double value) {
		return (value <= .04045) ? (value / 12.92) : std::pow((value + .055) / 1.055, 2.4);
	};
	return .2126 * linear(color.redF())
		+ .7152 * linear(color.greenF())
		+ .0722 * linear(color.blueF());
}

double contrast(QColor foreground, QColor background) {
	const auto fg = luminance(foreground);
	const auto bg = luminance(background);
	return (std::max(fg, bg) + .05) / (std::min(fg, bg) + .05);
}

void testHeaderStatusContrast(qreal scale) {
	auto before = canvas(scale);
	auto after = canvas(scale);
	const auto area = QRect(30, 20, 180, fixture::TopBarHeight);
	const auto base = QColor::fromRgb(fixture::TopBarBackground);
	{
		auto p = QPainter(&before);
		p.fillRect(area, QBrush(ChromeGradient(area, true, base)));
	}
	{
		auto p = QPainter(&after);
		PaintChatHeaderChrome(p, area, base, fixture::StatusBottomPadding);
	}
	const auto statusBottom = area.bottom() + 1 - fixture::StatusBottomPadding;
	// Includes every physical row above the true status-line bottom,
	// not just one font size or an ideal sample at the flat edge.
	const auto top = int(std::ceil(area.top() * scale));
	const auto end = int(std::ceil(statusBottom * scale));
	const auto firstX = int(std::ceil(area.left() * scale));
	const auto endX = int(std::floor((area.right() + 1) * scale));
	for (const auto rgb : { fixture::StatusIdle, fixture::StatusActive, fixture::StatusTyping }) {
		const auto foreground = QColor::fromRgb(rgb);
		const auto baseline = contrast(foreground, base);
		auto oldWorst = baseline;
		auto worst = baseline;
		for (auto y = top; y != end; ++y) {
			for (auto x = firstX; x != endX; ++x) {
				const auto pixel = after.pixelColor(x, y);
				require(pixel == base, "header status, title and icons retain base pixels");
				oldWorst = std::min(oldWorst, contrast(foreground, before.pixelColor(x, y)));
				worst = std::min(worst, contrast(foreground, pixel));
			}
		}
		require(oldWorst + .03 < baseline, "old full-height wash must demonstrate the status regression");
		require(std::abs(worst - baseline) < .001, "pinned status foreground retains upstream contrast");
		std::cout << std::fixed << std::setprecision(2) << "status contrast at " << scale
			<< "x: old " << oldWorst << " restored " << worst << '\n';
	}
	require(sample(after, area.center().x(), area.bottom() - 4.5) == ChromeAccent(base),
		"header still paints the jade line below the protected region");
	require(sample(after, area.left() + 10, area.bottom() - .5) != base,
		"header still paints a wash at the decorative edge outside the status row");
}

void testSmallAndTranslucent() {
	auto image = canvas(1.);
	auto p = QPainter(&image);
	PaintChromeAccent(p, QRect(20, 15, 24, 35), false, QColor(22, 32, 42, 155), 12);
	PaintChromeAccent(p, QRect(65, 15, 110, 30), false, QColor(23, 33, 43, 0), 0);
	PaintChromeAccent(p, QRect(65, 55, 110, 5), false, Qt::white, 0);
	p.end();
	const auto opacity = sample(image, 32.5, 20.5).alpha();
	require(opacity > 0 && opacity < 255, "translucent base doesn't gain an opaque accent");
	require(sample(image, 20.2, 15.2).alpha() == 0, "aura does not leak into rounded corner");
	require(sample(image, 120.5, 20.5).alpha() == 0, "transparent base shows no accent");
	require(sample(image, 120.5, 59.5).alpha() == 0, "tiny surface shows no accent");
}

} // namespace

int main() {
	auto count = 0;
	for (const auto scale : { 1., 1.5, 2. }) {
		testHeaderStatusContrast(scale);
		for (const auto atBottom : { false, true }) {
			for (const auto &background : { QColor(255, 255, 255), QColor(23, 33, 43) }) {
				testSurface(scale, atBottom, background);
				++count;
			}
		}
	}
	testSmallAndTranslucent();
	std::cout << "BEYGRAM_CHAT_CHROME_PAINTER_PASSED " << count
		<< " surfaces + transparency and bounds, Qt " << qVersion() << '\n';
}
