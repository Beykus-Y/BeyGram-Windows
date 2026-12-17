/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtWidgets/QDialog>

#include <functional>

class QComboBox;
class QLabel;
class QPushButton;

namespace BeyGram::Camera {

class BgCameraDialog final : public QDialog {
public:
	explicit BgCameraDialog(
		const QString &outputDir,
		QWidget *parent = nullptr);
	~BgCameraDialog() override;

	void setOnSendVideoNote(std::function<void(const QString &mp4Path)> cb);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	void refreshDevices();
	void startRecording();
	void stopRecording();
	void cancelRecording();

	QString _outputDir;
	QString _recordedPath;
	QElapsedTimer _elapsed;
	QTimer _tick;

	QComboBox *_cameraBox = nullptr;
	QComboBox *_micBox = nullptr;
	QLabel *_statusLabel = nullptr;
	QPushButton *_recordBtn = nullptr;
	QPushButton *_stopBtn = nullptr;
	QPushButton *_sendBtn = nullptr;
	std::function<void(const QString &)> _onSend;

};

} // namespace BeyGram::Camera
