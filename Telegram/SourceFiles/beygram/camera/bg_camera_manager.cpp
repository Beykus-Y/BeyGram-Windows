/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/camera/bg_camera_manager.h"

#include "beygram/music/beygram_music_service.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dshow.h>
#pragma comment(lib, "strmiids.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#endif // Q_OS_WIN

namespace BeyGram::Camera {
namespace {

#ifdef Q_OS_WIN
[[nodiscard]] std::vector<CaptureDeviceInfo> EnumerateDirectShow(
		const CLSID &category,
		bool isAudio) {
	std::vector<CaptureDeviceInfo> result;
	const auto hrInit = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	ICreateDevEnum *devEnum = nullptr;
	if (SUCCEEDED(::CoCreateInstance(
			CLSID_SystemDeviceEnum,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_ICreateDevEnum,
			reinterpret_cast<void**>(&devEnum))) && devEnum) {
		IEnumMoniker *enumMoniker = nullptr;
		if (devEnum->CreateClassEnumerator(category, &enumMoniker, 0) == S_OK
			&& enumMoniker) {
			IMoniker *moniker = nullptr;
			while (enumMoniker->Next(1, &moniker, nullptr) == S_OK) {
				IPropertyBag *propBag = nullptr;
				if (SUCCEEDED(moniker->BindToStorage(
						nullptr,
						nullptr,
						IID_IPropertyBag,
						reinterpret_cast<void**>(&propBag))) && propBag) {
					VARIANT varName;
					::VariantInit(&varName);
					if (SUCCEEDED(propBag->Read(L"FriendlyName", &varName, nullptr))
						&& varName.vt == VT_BSTR) {
						const auto name = QString::fromWCharArray(varName.bstrVal);
						result.push_back({ name, name, isAudio });
					}
					::VariantClear(&varName);
					propBag->Release();
				}
				moniker->Release();
			}
			enumMoniker->Release();
		}
		devEnum->Release();
	}
	if (SUCCEEDED(hrInit)) {
		::CoUninitialize();
	}
	return result;
}
#endif // Q_OS_WIN

} // namespace

BgCameraManager &BgCameraManager::Instance() {
	static BgCameraManager instance;
	return instance;
}

BgCameraManager::BgCameraManager(QObject *parent)
: QObject(parent)
, _ffmpeg(this) {
	QObject::connect(
		&_ffmpeg,
		&QProcess::finished,
		this,
		[this](int exitCode, QProcess::ExitStatus status) {
			// Restore full music volume without ever stopping playback (#1376).
			BeyGram::Music::BeyGramMusicService::Instance().audio().setDuckingFactor(1.0);
			const auto exists = QFile::exists(_activeOutputPath);
			const auto ok = (status == QProcess::NormalExit && exitCode == 0 && exists);
			if (!ok && exists) {
				_lastRecoveredPath = _activeOutputPath;
			}
			if (_onFinished) {
				auto cb = std::move(_onFinished);
				_onFinished = nullptr;
				cb(
					ok,
					ok
						? _activeOutputPath
						: QString::fromUtf8(_ffmpeg.readAllStandardError()));
			}
		});
}

BgCameraManager::~BgCameraManager() {
	stopVideoNoteCapture();
}

std::vector<CaptureDeviceInfo> BgCameraManager::enumerateVideoDevices() const {
#ifdef Q_OS_WIN
	return EnumerateDirectShow(CLSID_VideoInputDeviceCategory, false);
#else
	return {};
#endif // Q_OS_WIN
}

std::vector<CaptureDeviceInfo> BgCameraManager::enumerateAudioDevices() const {
#ifdef Q_OS_WIN
	return EnumerateDirectShow(CLSID_AudioInputDeviceCategory, true);
#else
	return {};
#endif // Q_OS_WIN
}

QString BgCameraManager::selectVideoEncoder(bool preferHw) const {
	if (!preferHw) {
		return u"libx264"_q;
	}
	// Hardware acceleration priority on Windows: NVENC -> AMF -> QSV -> x264.
	QProcess probe;
	probe.start(u"ffmpeg"_q, { u"-hide_banner"_q, u"-encoders"_q });
	if (probe.waitForFinished(1500)) {
		const auto out = QString::fromUtf8(probe.readAllStandardOutput());
		if (out.contains(u"h264_nvenc"_q)) return u"h264_nvenc"_q;
		if (out.contains(u"h264_amf"_q)) return u"h264_amf"_q;
		if (out.contains(u"h264_qsv"_q)) return u"h264_qsv"_q;
	}
	return u"libx264"_q;
}

bool BgCameraManager::startVideoNoteCapture(
		const VideoNoteCaptureConfig &config,
		const QString &outputMp4Path,
		std::function<void(bool, QString)> onFinished) {
	if (isCapturing() || config.videoDeviceName.isEmpty()) {
		return false;
	}
	// Configurable music ducking (#1376): off by default so music never stops.
	const auto &mix = BeyGram::Music::BeyGramMusicService::Instance().model().bgMix();
	if (mix.duckOnVoiceOrVideoCapture) {
		BeyGram::Music::BeyGramMusicService::Instance().audio().setDuckingFactor(
			mix.duckFactor);
	}
	_activeOutputPath = outputMp4Path;
	_onFinished = std::move(onFinished);

	const auto size = (config.resolutionPx >= 640) ? 640 : 480;
	const auto inputSpec = config.audioDeviceName.isEmpty()
		? u"video=%1"_q.arg(config.videoDeviceName)
		: u"video=%1:audio=%2"_q.arg(
			config.videoDeviceName,
			config.audioDeviceName);
	const auto cropFilter = u"crop='min(iw,ih)':'min(iw,ih)',scale=%1:%1"_q
		.arg(size);
	const auto encoder = selectVideoEncoder(config.preferHardwareAccel);

	_ffmpeg.start(u"ffmpeg"_q, {
		u"-y"_q,
		u"-f"_q, u"dshow"_q,
		u"-framerate"_q, QString::number(config.fps),
		u"-i"_q, inputSpec,
		u"-vf"_q, cropFilter,
		u"-c:v"_q, encoder,
		u"-pix_fmt"_q, u"yuv420p"_q,
		u"-movflags"_q, u"+faststart"_q,
		outputMp4Path,
	});
	return _ffmpeg.waitForStarted(2000);
}

void BgCameraManager::stopVideoNoteCapture() {
	if (_ffmpeg.state() != QProcess::NotRunning) {
		_ffmpeg.write("q\n");
		if (!_ffmpeg.waitForFinished(2500)) {
			_ffmpeg.kill();
			_ffmpeg.waitForFinished(1000);
		}
	}
}

bool BgCameraManager::isCapturing() const {
	return _ffmpeg.state() != QProcess::NotRunning;
}

} // namespace BeyGram::Camera
