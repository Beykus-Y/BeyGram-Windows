/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_gl_backdrop.h"

#include "ui/power_saving.h"

#include <QtGui/QOpenGLShaderProgram>
#include <QtGui/QPainter>

#include <algorithm>

namespace Ui::BeyGram {
namespace {

constexpr auto kQuadVertexSource = R"(
attribute vec2 a_pos;
varying vec2 v_texcoord;
void main() {
	v_texcoord = a_pos * 0.5 + 0.5;
	gl_Position = vec4(a_pos, 0.0, 1.0);
}
)";

} // namespace

QColor ExtractVibrantAccent(const QImage &cover) {
	if (cover.isNull()) {
		return {};
	}
	const auto scaled = cover.scaled(
		24,
		24,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
	double bestScore = -1.0;
	QColor best(0x6A, 0x4F, 0xDC);
	for (int y = 0; y < scaled.height(); ++y) {
		for (int x = 0; x < scaled.width(); ++x) {
			const auto c = QColor::fromRgb(scaled.pixel(x, y));
			float h = 0.0f, s = 0.0f, l = 0.0f;
			c.getHslF(&h, &s, &l);
			const auto midBias = 1.0 - std::abs(l - 0.52) * 1.6;
			const auto score = s * std::max(0.1, midBias);
			if (score > bestScore) {
				bestScore = score;
				best = c;
			}
		}
	}
	return best;
}

BeyGramGlBackdrop::BeyGramGlBackdrop(QWidget *parent)
: QOpenGLWidget(parent)
, _colors(TokensFor(ThemePreset::Warm, ThemeMode::Dark, true)) {
	setAttribute(Qt::WA_TransparentForMouseEvents, true);
	_clock.start();
	QObject::connect(&_tick, &QTimer::timeout, this, [this] {
		update();
	});
	updateTimerRate();
}

BeyGramGlBackdrop::~BeyGramGlBackdrop() {
	makeCurrent();
	_program.reset();
	doneCurrent();
}

void BeyGramGlBackdrop::setColors(const ColorTokens &colors, bool dark) {
	_colors = colors;
	_dark = dark;
	update();
}

void BeyGramGlBackdrop::setAudioEnergy(float energy01) {
	_energy = std::clamp(energy01, 0.0f, 1.0f);
}

void BeyGramGlBackdrop::setMotionPreset(MotionPreset preset) {
	if (_motion == preset) {
		return;
	}
	_motion = preset;
	updateTimerRate();
}

void BeyGramGlBackdrop::updateTimerRate() {
	if (PowerSaving::On(PowerSaving::kChatEffects)) {
		_tick.stop();
		return;
	}
	switch (_motion) {
	case MotionPreset::Full:
		_tick.start(16);
		break;
	case MotionPreset::Reduced:
		_tick.start(50);
		break;
	case MotionPreset::Instant:
		_tick.stop();
		break;
	}
}

void BeyGramGlBackdrop::initializeGL() {
	initializeOpenGLFunctions();
	_program = std::make_unique<QOpenGLShaderProgram>();
	const auto frag = AmbientShader::FullFragmentSource();
	if (!_program->addShaderFromSourceCode(QOpenGLShader::Vertex, kQuadVertexSource)
		|| !_program->addShaderFromSourceCode(QOpenGLShader::Fragment, frag)
		|| !_program->link()) {
		_program.reset();
		_glFailed = true;
		_glReady = false;
		return;
	}
	_glReady = true;
	_glFailed = false;
}

void BeyGramGlBackdrop::resizeGL(int w, int h) {
	glViewport(0, 0, w, h);
}

void BeyGramGlBackdrop::paintGL() {
	if (!_glReady || !_program) {
		return;
	}
	static const GLfloat kQuad[] = {
		-1.0f, -1.0f,
		 1.0f, -1.0f,
		-1.0f,  1.0f,
		 1.0f,  1.0f,
	};
	const auto timeSec = static_cast<float>(_clock.elapsed()) * 0.001f;
	_program->bind();
	_shader.setUniforms(_program.get(), timeSec, _energy, _colors, _dark);
	const auto loc = _program->attributeLocation("a_pos");
	_program->enableAttributeArray(loc);
	_program->setAttributeArray(loc, GL_FLOAT, kQuad, 2);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	_program->disableAttributeArray(loc);
	_program->release();
}

void BeyGramGlBackdrop::paintEvent(QPaintEvent *event) {
	if (_glFailed) {
		QPainter p(this);
		const auto phase = static_cast<double>(_clock.elapsed()) * 0.0005;
		AmbientShader::PaintSoftwareFallback(p, rect(), _colors, phase, _dark);
		return;
	}
	QOpenGLWidget::paintEvent(event);
}

} // namespace Ui::BeyGram
