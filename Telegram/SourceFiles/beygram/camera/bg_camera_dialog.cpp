/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/camera/bg_camera_dialog.h"

#include "beygram/camera/bg_camera_manager.h"
#include "lang/lang_keys.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_glass.h"
#include "ui/beygram/beygram_theme.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

namespace BeyGram::Camera {

BgCameraDialog::BgCameraDialog(
	const QString &outputDir,
	QWidget *parent)
: QDialog(parent)
, _outputDir(outputDir) {
	setWindowTitle(tr::lng_beygram_camera_title(tr::now));
	resize(420, 480);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(16, 210, 16, 16);
	root->setSpacing(10);

	_statusLabel = new QLabel(tr::lng_beygram_camera_ready(tr::now), this);
	_statusLabel->setAlignment(Qt::AlignCenter);
	root->addWidget(_statusLabel);

	_cameraBox = new QComboBox(this);
	_micBox = new QComboBox(this);
	root->addWidget(_cameraBox);
	root->addWidget(_micBox);

	auto *actions = new QHBoxLayout();
	_recordBtn = new QPushButton(tr::lng_beygram_camera_record(tr::now), this);
	_stopBtn = new QPushButton(tr::lng_beygram_camera_stop(tr::now), this);
	_sendBtn = new QPushButton(tr::lng_beygram_camera_send(tr::now), this);
	auto *cancelBtn = new QPushButton(tr::lng_cancel(tr::now), this);

	_stopBtn->setEnabled(false);
	_sendBtn->setEnabled(false);
	actions->addWidget(_recordBtn);
	actions->addWidget(_stopBtn);
	actions->addWidget(_sendBtn);
	actions->addWidget(cancelBtn);
	root->addLayout(actions);

	QObject::connect(_recordBtn, &QPushButton::clicked, this, [this] {
		startRecording();
	});
	QObject::connect(_stopBtn, &QPushButton::clicked, this, [this] {
		stopRecording();
	});
	QObject::connect(_sendBtn, &QPushButton::clicked, this, [this] {
		if (!_recordedPath.isEmpty() && QFile::exists(_recordedPath) && _onSend) {
			_onSend(_recordedPath);
		}
		accept();
	});
	QObject::connect(cancelBtn, &QPushButton::clicked, this, [this] {
		cancelRecording();
		reject();
	});

	_tick.setInterval(200);
	QObject::connect(&_tick, &QTimer::timeout, this, [this] {
		if (BgCameraManager::Instance().isCapturing()) {
			const auto sec = _elapsed.elapsed() / 1000;
			_statusLabel->setText(u"REC 00:%1"_q.arg(sec, 2, 10, QLatin1Char('0')));
		}
	});

	refreshDevices();
}

BgCameraDialog::~BgCameraDialog() {
	BgCameraManager::Instance().stopVideoNoteCapture();
}

void BgCameraDialog::setOnSendVideoNote(
		std::function<void(const QString &)> cb) {
	_onSend = std::move(cb);
}

void BgCameraDialog::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const auto colors = Ui::BeyGram::TokensFor(
		Ui::BeyGram::ThemePreset::Warm,
		Ui::BeyGram::ThemeMode::Dark,
		true);
	const auto design = Ui::BeyGram::ResolveDesignTokens(
		Ui::BeyGram::CurrentDesignProfile(),
		colors,
		true);
	Ui::BeyGram::PaintGlassSurface(p, rect(), design.panelRadius, design, colors, true);

	// 1:1 circular video-note viewfinder mask at the top center.
	const auto diameter = 176;
	const auto circleRect = QRect(
		(width() - diameter) / 2,
		18,
		diameter,
		diameter);
	QPainterPath clip;
	clip.addEllipse(circleRect);
	p.save();
	p.setClipPath(clip);
	p.fillRect(circleRect, colors.surface2);
	p.restore();
	p.setPen(QPen(
		BgCameraManager::Instance().isCapturing() ? colors.danger : colors.accent,
		3));
	p.drawEllipse(circleRect);
}

void BgCameraDialog::refreshDevices() {
	_cameraBox->clear();
	for (const auto &d : BgCameraManager::Instance().enumerateVideoDevices()) {
		_cameraBox->addItem(d.name);
	}
	if (_cameraBox->count() == 0) {
		_cameraBox->addItem(tr::lng_beygram_camera_no_devices(tr::now));
		_recordBtn->setEnabled(false);
	}
	_micBox->clear();
	for (const auto &d : BgCameraManager::Instance().enumerateAudioDevices()) {
		_micBox->addItem(d.name);
	}
}

void BgCameraDialog::startRecording() {
	if (_cameraBox->count() == 0) {
		return;
	}
	QDir().mkpath(_outputDir);
	_recordedPath = QDir(_outputDir).filePath(
		u"bg_videonote_%1.mp4"_q.arg(QDateTime::currentMSecsSinceEpoch()));
	VideoNoteCaptureConfig cfg;
	cfg.videoDeviceName = _cameraBox->currentText();
	if (_micBox->count() > 0) {
		cfg.audioDeviceName = _micBox->currentText();
	}
	const auto started = BgCameraManager::Instance().startVideoNoteCapture(
		cfg,
		_recordedPath,
		[this](bool ok, QString result) {
			_tick.stop();
			_recordBtn->setEnabled(true);
			_stopBtn->setEnabled(false);
			_sendBtn->setEnabled(ok);
			_statusLabel->setText(ok
				? tr::lng_beygram_camera_preview_ready(tr::now)
				: result);
			update();
		});
	if (started) {
		_elapsed.start();
		_tick.start();
		_recordBtn->setEnabled(false);
		_stopBtn->setEnabled(true);
		_sendBtn->setEnabled(false);
		update();
	}
}

void BgCameraDialog::stopRecording() {
	BgCameraManager::Instance().stopVideoNoteCapture();
}

void BgCameraDialog::cancelRecording() {
	BgCameraManager::Instance().stopVideoNoteCapture();
	if (!_recordedPath.isEmpty()) {
		QFile::remove(_recordedPath);
		_recordedPath.clear();
	}
}

} // namespace BeyGram::Camera
