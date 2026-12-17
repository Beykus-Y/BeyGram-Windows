/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>

#include <functional>
#include <vector>

namespace BeyGram::Camera {

struct CaptureDeviceInfo {
	QString id;
	QString name;
	bool isAudio = false;
};

struct VideoNoteCaptureConfig {
	QString videoDeviceName;
	QString audioDeviceName;
	int resolutionPx = 480; // 480 or 640 (1:1 square crop)
	int fps = 30;
	bool preferHardwareAccel = true;
};

class BgCameraManager final : public QObject {
public:
	static BgCameraManager &Instance();

	explicit BgCameraManager(QObject *parent = nullptr);
	~BgCameraManager() override;

	[[nodiscard]] std::vector<CaptureDeviceInfo> enumerateVideoDevices() const;
	[[nodiscard]] std::vector<CaptureDeviceInfo> enumerateAudioDevices() const;

	// Starts 1:1 circular video-note capture using FFmpeg DirectShow +
	// hardware H.264 encoder probing (NVENC -> AMF -> QSV -> libx264).
	bool startVideoNoteCapture(
		const VideoNoteCaptureConfig &config,
		const QString &outputMp4Path,
		std::function<void(bool ok, QString outputOrError)> onFinished);
	void stopVideoNoteCapture();
	[[nodiscard]] bool isCapturing() const;

	// Coexistence hook (#1376): pause/restore active music during capture.
	void setMusicCoexistenceCallbacks(
		std::function<void()> pauseMusic,
		std::function<void()> resumeMusic);

private:
	[[nodiscard]] QString selectVideoEncoder(bool preferHw) const;

	QProcess _ffmpeg;
	QString _activeOutputPath;
	std::function<void(bool, QString)> _onFinished;
	std::function<void()> _pauseMusic;
	std::function<void()> _resumeMusic;

};

} // namespace BeyGram::Camera
