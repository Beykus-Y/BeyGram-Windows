/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_glass.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <QtWidgets/QWidget>

#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace Ui::BeyGram {
namespace {

[[nodiscard]] QColor WithAlpha(QColor color, int alpha) {
	color.setAlpha(std::clamp(alpha, 0, 255));
	return color;
}

} // namespace

void PaintGlassSurface(
		QPainter &p,
		const QRect &rect,
		int radius,
		const DesignTokens &design,
		const ColorTokens &colors,
		bool dark) {
	if (rect.isEmpty()) {
		return;
	}
	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);

	const auto r = std::max(0, radius);
	const auto rf = QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5);
	QPainterPath path;
	path.addRoundedRect(rf, r, r);

	const auto fillAlpha = design.usesGlass ? design.glassSurfaceAlpha : 255;
	auto base = colors.surface;
	base.setAlpha(fillAlpha);
	p.fillPath(path, base);

	if (design.usesGlass) {
		QLinearGradient sheen(rf.topLeft(), rf.bottomLeft());
		const auto topAlpha = dark ? 24 : 52;
		const auto midAlpha = dark ? 6 : 14;
		sheen.setColorAt(0.0, WithAlpha(QColor(255, 255, 255), topAlpha));
		sheen.setColorAt(0.35, WithAlpha(QColor(255, 255, 255), midAlpha));
		sheen.setColorAt(1.0, WithAlpha(colors.accent, dark ? 14 : 8));
		p.fillPath(path, sheen);
	}

	if (design.usesSpecularRim || design.rimAlpha > 0) {
		const auto rimColor = design.usesSpecularRim
			? WithAlpha(
				dark ? QColor(255, 255, 255) : colors.accentInk,
				design.rimAlpha)
			: WithAlpha(colors.line, 255);
		p.setPen(QPen(rimColor, design.hairlineWidth));
		p.drawPath(path);
	}

	p.restore();
}

void PaintAmbientBackdrop(
		QPainter &p,
		const QRect &rect,
		const ColorTokens &colors,
		double phase,
		bool dark) {
	if (rect.isEmpty()) {
		return;
	}
	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	p.fillRect(rect, colors.bg);

	const auto w = static_cast<double>(rect.width());
	const auto h = static_cast<double>(rect.height());
	const auto cx1 = rect.left() + w * (0.28 + 0.12 * std::cos(phase));
	const auto cy1 = rect.top() + h * (0.25 + 0.10 * std::sin(phase));
	QRadialGradient g1(QPointF(cx1, cy1), std::max(w, h) * 0.65);
	g1.setColorAt(0.0, WithAlpha(colors.accent, dark ? 56 : 36));
	g1.setColorAt(1.0, WithAlpha(colors.accent, 0));
	p.fillRect(rect, g1);

	const auto cx2 = rect.left() + w * (0.76 - 0.10 * std::sin(phase * 0.7));
	const auto cy2 = rect.top() + h * (0.72 + 0.08 * std::cos(phase * 0.7));
	QRadialGradient g2(QPointF(cx2, cy2), std::max(w, h) * 0.55);
	g2.setColorAt(0.0, WithAlpha(colors.accentInk, dark ? 42 : 26));
	g2.setColorAt(1.0, WithAlpha(colors.accentInk, 0));
	p.fillRect(rect, g2);

	p.restore();
}

void ApplyWindowBackdrop(
		QWidget *window,
		DesignStyle style,
		GlassQuality quality,
		bool dark) {
	if (!window) {
		return;
	}
#ifdef Q_OS_WIN
	const auto hwnd = reinterpret_cast<HWND>(window->winId());
	if (!hwnd) {
		return;
	}
	const auto dwm = ::LoadLibraryW(L"dwmapi.dll");
	if (!dwm) {
		return;
	}
	using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(
		HWND,
		DWORD,
		LPCVOID,
		DWORD);
	const auto setAttr = reinterpret_cast<DwmSetWindowAttributeFn>(
		::GetProcAddress(dwm, "DwmSetWindowAttribute"));
	if (setAttr) {
		constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
		constexpr DWORD kDwmwaSystemBackdropType = 38;
		constexpr int kDwmSbtNone = 1;
		constexpr int kDwmSbtMainWindow = 2; // Mica
		constexpr int kDwmSbtTransientWindow = 3; // Acrylic

		const BOOL darkMode = dark ? TRUE : FALSE;
		setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

		int backdrop = kDwmSbtNone;
		if (style == DesignStyle::LiquidGlass && quality != GlassQuality::Lite) {
			backdrop = (quality == GlassQuality::High)
				? kDwmSbtTransientWindow
				: kDwmSbtMainWindow;
		}
		setAttr(hwnd, kDwmwaSystemBackdropType, &backdrop, sizeof(backdrop));
	}
	::FreeLibrary(dwm);
#else
	Q_UNUSED(style);
	Q_UNUSED(quality);
	Q_UNUSED(dark);
#endif // Q_OS_WIN
}

} // namespace Ui::BeyGram
