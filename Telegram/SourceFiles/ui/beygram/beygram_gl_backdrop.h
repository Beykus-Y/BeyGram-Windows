/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_ambient_shader.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_theme.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtGui/QImage>
#include <QtGui/QOpenGLFunctions>
#include <QtOpenGLWidgets/QOpenGLWidget>

#include <memory>

class QOpenGLShaderProgram;

namespace Ui::BeyGram {

// Extracts a vibrant accent color from track cover artwork for dynamic
// music backgrounds.
[[nodiscard]] QColor ExtractVibrantAccent(const QImage &cover);

// Active GPU-accelerated GLSL backdrop widget running AmbientShader,
// with automatic software QPainter fallback if OpenGL is unavailable.
class BeyGramGlBackdrop final
	: public QOpenGLWidget
	, protected QOpenGLFunctions {
public:
	explicit BeyGramGlBackdrop(QWidget *parent = nullptr);
	~BeyGramGlBackdrop() override;

	void setColors(const ColorTokens &colors, bool dark);
	void setAudioEnergy(float energy01);
	void setMotionPreset(MotionPreset preset);

protected:
	void initializeGL() override;
	void resizeGL(int w, int h) override;
	void paintGL() override;
	void paintEvent(QPaintEvent *event) override;

private:
	void updateTimerRate();

	AmbientShader _shader;
	std::unique_ptr<QOpenGLShaderProgram> _program;
	bool _glReady = false;
	bool _glFailed = false;

	ColorTokens _colors;
	bool _dark = true;
	float _energy = 0.0f;
	MotionPreset _motion = MotionPreset::Full;
	QElapsedTimer _clock;
	QTimer _tick;

};

} // namespace Ui::BeyGram
