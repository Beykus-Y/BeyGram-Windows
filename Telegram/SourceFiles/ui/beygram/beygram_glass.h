/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_theme.h"

#include <QtCore/QRect>

class QPainter;
class QWidget;

namespace Ui::BeyGram {

// Draws a Design System v2 surface (translucent frosted panel + specular rim
// for LiquidGlass/Signature, or crisp elevated surface for Material/Default).
void PaintGlassSurface(
	QPainter &p,
	const QRect &rect,
	int radius,
	const DesignTokens &design,
	const ColorTokens &colors,
	bool dark);

// Draws a subtle ambient mesh gradient backdrop driven by the active theme
// accent and surface tokens (for Music Hub, dynamic chat header, etc.).
void PaintAmbientBackdrop(
	QPainter &p,
	const QRect &rect,
	const ColorTokens &colors,
	double phase,
	bool dark);

// Applies native Windows 11 DWM Mica/Acrylic + immersive dark mode to a
// top-level window when LiquidGlass is active, with safe Win10 fallback.
void ApplyWindowBackdrop(
	QWidget *window,
	DesignStyle style,
	GlassQuality quality,
	bool dark);

} // namespace Ui::BeyGram
