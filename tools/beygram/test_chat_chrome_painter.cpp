// An offscreen contract for the actual BeyGram helper, not the full chat UI.
#include "ui/chat/beygram_chat_chrome.h"

#include <QtCore/QtGlobal>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using Ui::BeyGram::ChromeAccent;
using Ui::BeyGram::ChromeGradient;
using Ui::BeyGram::ChromeTint;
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
