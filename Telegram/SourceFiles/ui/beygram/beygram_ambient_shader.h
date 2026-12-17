/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_theme.h"
#include "ui/gl/gl_shader.h"

#include <QtCore/QRect>
#include <QtGui/QColor>

class QOpenGLFunctions;
class QOpenGLShaderProgram;
class QPainter;

namespace Ui::BeyGram {

// GPU-accelerated GLSL fragment shader for dynamic animated chat & music
// backgrounds (4-point animated mesh gradient + subtle dithering + audio
// energy boost), with automatic QPainter fallback when GL is unavailable.
class AmbientShader final {
public:
	AmbientShader() = default;

	[[nodiscard]] static Ui::GL::ShaderPart FragmentPart();
	[[nodiscard]] static QString FullFragmentSource();

	void setUniforms(
		QOpenGLShaderProgram *program,
		float timeSec,
		float audioEnergy01,
		const ColorTokens &colors,
		bool dark) const;

	static void PaintSoftwareFallback(
		QPainter &p,
		const QRect &rect,
		const ColorTokens &colors,
		double phase,
		bool dark);

};

} // namespace Ui::BeyGram
