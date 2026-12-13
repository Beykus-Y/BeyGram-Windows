/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/chat/beygram_chat_chrome.h"

#include "styles/style_chat.h"

#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

namespace Ui::BeyGram {
namespace {

constexpr auto kLightAccent = QRgb(0x2A7F76);
constexpr auto kDarkAccent = QRgb(0x56C0B5);
constexpr auto kLightTint = 0.07;
constexpr auto kDarkTint = 0.12;
constexpr auto kDarkThreshold = 128;

[[nodiscard]] bool IsDark(const QColor &background) {
	return (background.lightness() < kDarkThreshold);
}

[[nodiscard]] QColor Blend(
		const QColor &base,
		const QColor &accent,
		double amount) {
	const auto mix = [&](int from, int to) {
		return qRound(from + (to - from) * amount);
	};
	return QColor(
		mix(base.red(), accent.red()),
		mix(base.green(), accent.green()),
		mix(base.blue(), accent.blue()),
		base.alpha());
}

constexpr auto kBottom = ComputeAccentGeometry(
	0, 0, 800, 50, true, 96, 2, 4);
constexpr auto kTop = ComputeAccentGeometry(
	0, 0, 800, 50, false, 96, 2, 4);
constexpr auto kNarrow = ComputeAccentGeometry(
	0, 0, 100, 50, true, 96, 2, 4);
constexpr auto kHidpi = ComputeAccentGeometry(
	0, 0, 1600, 100, true, 192, 4, 8);
constexpr auto kTiny = ComputeAccentGeometry(
	0, 0, 20, 5, true, 96, 2, 4);

static_assert(kBottom.x == 352 && kBottom.y == 44);
static_assert(kBottom.width == 96 && kBottom.height == 2);
static_assert(kTop.x == 352 && kTop.y == 4);
static_assert(kNarrow.x == 4 && kNarrow.width == 92);
static_assert(kNarrow.y == 44 && kNarrow.height == 2);
static_assert(kHidpi.x == 704 && kHidpi.y == 88);
static_assert(kHidpi.width == 192 && kHidpi.height == 4);
static_assert(kTiny.width == 12 && kTiny.height == 0);

} // namespace

QColor ChromeAccent(const QColor &background) {
	return QColor(IsDark(background) ? kDarkAccent : kLightAccent);
}

QColor ChromeTint(const QColor &background) {
	return Blend(
		background,
		ChromeAccent(background),
		IsDark(background) ? kDarkTint : kLightTint);
}

QLinearGradient ChromeGradient(
		const QRect &area,
		bool atBottom,
		const QColor &background) {
	auto gradient = QLinearGradient(area.topLeft(), area.bottomLeft());
	const auto tint = ChromeTint(background);
	if (atBottom) {
		gradient.setColorAt(0., background);
		gradient.setColorAt(1., tint);
	} else {
		gradient.setColorAt(0., tint);
		gradient.setColorAt(1., background);
	}
	return gradient;
}

void PaintChatHeaderChrome(
		QPainter &p,
		const QRect &area,
		const QColor &background,
		int statusBottomPadding) {
	if (area.isEmpty()) {
		return;
	}
	// Keep the full status row and a one-style-pixel guard on the
	// original background, independent of status color or chat width.
	const auto stripHeight = std::clamp(statusBottomPadding - 1, 0, area.height());
	const auto plainHeight = area.height() - stripHeight;
	const auto plain = QRect(area.topLeft(), QSize(area.width(), plainHeight));
	p.fillRect(plain, background);
	if (!stripHeight) {
		return;
	}
	const auto strip = QRect(
		area.x(),
		area.y() + plainHeight,
		area.width(),
		stripHeight);
	p.fillRect(strip, QBrush(ChromeGradient(strip, true, background)));
	p.save();
	p.setClipRect(strip, Qt::IntersectClip);
	PaintChromeAccent(p, area, true, background);
	p.restore();
}

void PaintChromeAccent(
		QPainter &p,
		const QRect &area,
		bool atBottom,
		const QColor &background,
		int radius) {
	const auto geometry = ComputeAccentGeometry(
		area.x(),
		area.y(),
		area.width(),
		area.height(),
		atBottom,
		st::beygramChromeAccentWidth,
		st::beygramChromeAccentHeight,
		st::beygramChromeAccentInset);
	if (geometry.width <= 0 || geometry.height <= 0 || !background.alpha()) {
		return;
	}
	auto accent = ChromeAccent(background);
	accent.setAlpha(background.alpha());
	const auto layers = st::beygramChromeAccentAuraLayers;
	const auto step = st::beygramChromeAccentAuraStep;
	const auto opacity = IsDark(background)
		? st::beygramChromeAccentAuraOpacityDark
		: st::beygramChromeAccentAuraOpacityLight;
	auto surface = QPainterPath();
	surface.addRoundedRect(QRectF(area), radius, radius);
	p.save();
	{
		p.setClipPath(surface, Qt::IntersectClip);
		p.setRenderHint(QPainter::Antialiasing);

		auto aura = accent;
		aura.setAlphaF(opacity * background.alphaF() / std::max(layers, 1));
		p.setPen(Qt::NoPen);
		for (auto i = layers; i > 0; --i) {
			const auto grow = step * i;
			p.setBrush(aura);
			p.drawRoundedRect(
				QRect(
					geometry.x - grow,
					geometry.y - grow,
					geometry.width + 2 * grow,
					geometry.height + 2 * grow),
				(geometry.height + 2 * grow) / 2.,
				(geometry.height + 2 * grow) / 2.);
		}
		p.setBrush(accent);
		p.drawRoundedRect(
			QRect(
				geometry.x,
				geometry.y,
				geometry.width,
				geometry.height),
			geometry.height / 2.,
			geometry.height / 2.);
	}
	p.restore();
}

} // namespace Ui::BeyGram
