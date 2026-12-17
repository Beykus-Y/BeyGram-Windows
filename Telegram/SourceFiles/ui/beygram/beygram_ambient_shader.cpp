/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_ambient_shader.h"

#include "ui/beygram/beygram_glass.h"

#include <QtGui/QOpenGLShaderProgram>
#include <QtGui/QVector3D>

namespace Ui::BeyGram {
namespace {

[[nodiscard]] QVector3D ToVec3(const QColor &c) {
	return QVector3D(c.redF(), c.greenF(), c.blueF());
}

} // namespace

Ui::GL::ShaderPart AmbientShader::FragmentPart() {
	return {
		.header = uR"(
uniform float u_time;
uniform float u_energy;
uniform vec3 u_bg;
uniform vec3 u_surface;
uniform vec3 u_accent;
uniform vec3 u_accentInk;
uniform float u_dark;
varying vec2 v_texcoord;
)"_q,
		.body = uR"(
	vec2 uv = v_texcoord;
	float t = u_time * 0.45;
	vec2 p1 = vec2(0.28 + 0.14 * cos(t), 0.25 + 0.12 * sin(t * 0.8));
	vec2 p2 = vec2(0.74 - 0.12 * sin(t * 0.7), 0.72 + 0.10 * cos(t * 0.6));
	vec2 p3 = vec2(0.50 + 0.16 * sin(t * 0.5), 0.48 - 0.14 * cos(t * 0.9));

	float w1 = exp(-3.4 * dot(uv - p1, uv - p1));
	float w2 = exp(-3.0 * dot(uv - p2, uv - p2));
	float w3 = exp(-2.8 * dot(uv - p3, uv - p3));

	float intensity = mix(0.16, 0.34, clamp(u_energy, 0.0, 1.0));
	float darkBoost = mix(0.75, 1.15, u_dark);

	vec3 col = u_bg;
	col = mix(col, u_accent, clamp(w1 * intensity * darkBoost, 0.0, 0.65));
	col = mix(col, u_accentInk, clamp(w2 * intensity * 0.85 * darkBoost, 0.0, 0.55));
	col = mix(col, u_surface, clamp(w3 * 0.22, 0.0, 0.35));

	// Subtle film dither to prevent gradient banding on 8-bit displays.
	float n = fract(sin(dot(uv * 512.0, vec2(12.9898, 78.233))) * 43758.5453);
	col += (n - 0.5) * (1.0 / 255.0);

	gl_FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
)"_q,
	};
}

QString AmbientShader::FullFragmentSource() {
	return Ui::GL::FragmentShader({ FragmentPart() });
}

void AmbientShader::setUniforms(
		QOpenGLShaderProgram *program,
		float timeSec,
		float audioEnergy01,
		const ColorTokens &colors,
		bool dark) const {
	if (!program) {
		return;
	}
	program->setUniformValue("u_time", timeSec);
	program->setUniformValue("u_energy", audioEnergy01);
	program->setUniformValue("u_bg", ToVec3(colors.bg));
	program->setUniformValue("u_surface", ToVec3(colors.surface));
	program->setUniformValue("u_accent", ToVec3(colors.accent));
	program->setUniformValue("u_accentInk", ToVec3(colors.accentInk));
	program->setUniformValue("u_dark", dark ? 1.0f : 0.0f);
}

void AmbientShader::PaintSoftwareFallback(
		QPainter &p,
		const QRect &rect,
		const ColorTokens &colors,
		double phase,
		bool dark) {
	PaintAmbientBackdrop(p, rect, colors, phase, dark);
}

} // namespace Ui::BeyGram
