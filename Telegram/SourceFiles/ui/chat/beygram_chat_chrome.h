/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtCore/QRect>
#include <QtGui/QColor>
#include <QtGui/QLinearGradient>

#include <algorithm>

class QPainter;

namespace Ui::BeyGram {

struct AccentGeometry {
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
};

[[nodiscard]] constexpr AccentGeometry ComputeAccentGeometry(
		int areaX,
		int areaY,
		int areaWidth,
		int areaHeight,
		bool atBottom,
		int accentWidth,
		int accentHeight,
		int inset) {
	const auto availableWidth = std::max(areaWidth - 2 * inset, 0);
	const auto availableHeight = std::max(areaHeight - 2 * inset, 0);
	const auto width = std::min(accentWidth, availableWidth);
	const auto height = std::min(accentHeight, availableHeight);
	return {
		areaX + (areaWidth - width) / 2,
		atBottom
			? (areaY + areaHeight - inset - height)
			: (areaY + inset),
		width,
		height,
	};
}

[[nodiscard]] QColor ChromeAccent(const QColor &background);
[[nodiscard]] QColor ChromeTint(const QColor &background);
[[nodiscard]] QLinearGradient ChromeGradient(
	const QRect &area,
	bool atBottom,
	const QColor &background);
void PaintChatHeaderChrome(
	QPainter &p,
	const QRect &area,
	const QColor &background,
	int statusBottomPadding);
void PaintChromeAccent(
	QPainter &p,
	const QRect &area,
	bool atBottom,
	const QColor &background,
	int radius = 0);

} // namespace Ui::BeyGram
