/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "beygram/music/beygram_music_model.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtNetwork/QNetworkAccessManager>

#include <array>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

class QNetworkReply;

namespace BeyGram::Music {

class BeyGramAudioEngine final : public QObject {
public:
	explicit BeyGramAudioEngine(QObject *parent = nullptr);
	~BeyGramAudioEngine() override;

	void setCacheDir(const QString &cacheDir);

	// Loads a local file path or streams/caches an HTTP(S) audio URL,
	// cancelling any previous in-flight download.
	void playSource(
		const QString &trackId,
		const QString &pathOrUrl,
		bool smartPreview = false);
	// Opens a secondary FFmpeg deck for true dual-deck equal-power BG Mix
	// crossfading when a track is already playing.
	void crossfadeToSource(
		const QString &trackId,
		const QString &pathOrUrl,
		int crossfadeMs = 4500);
	void pause();
	void resume();
	void stop();
	void seekMs(qint64 positionMs);

	void setVolume(double volume01);
	void setDuckingFactor(double factor01);
	void setEqualizer(const EqualizerSettings &eq);
	void setBgMix(const BgMixSettings &mix);

	[[nodiscard]] bool isPlaying() const { return _playing.load(); }
	[[nodiscard]] qint64 positionMs() const { return _positionMs.load(); }
	[[nodiscard]] qint64 durationMs() const { return _durationMs.load(); }

	// Thread-safe 24-band normalized [0..1] energy snapshot for BG Wave.
	[[nodiscard]] std::array<float, 24> spectrum24() const;

	void setOnTrackFinished(std::function<void()> cb);
	void setOnError(std::function<void(QString)> cb);

private:
	void startDecodeThread(const QString &localPath, bool smartPreview);
	void stopDecodeThread();
	void cancelActiveDownload();
	void enforceCacheLimit() const;
	[[nodiscard]] QString cacheFilePathFor(
		const QString &trackId,
		const QString &url) const;

	QString _cacheDir;
	QNetworkAccessManager _nam;
	QPointer<QNetworkReply> _activeDownload;

	std::atomic<bool> _playing{ false };
	std::atomic<bool> _paused{ false };
	std::atomic<bool> _stopRequested{ false };
	std::atomic<qint64> _seekRequestMs{ -1 };
	std::atomic<qint64> _positionMs{ 0 };
	std::atomic<qint64> _durationMs{ 0 };
	std::atomic<double> _volume{ 0.85 };
	std::atomic<double> _ducking{ 1.0 };
	std::atomic<uint64_t> _eqGeneration{ 1 };

	mutable std::mutex _crossfadeMutex;
	QString _incomingDeckPath;
	int _incomingCrossfadeMs = 0;

	mutable std::mutex _dspMutex;
	EqualizerSettings _eq;
	BgMixSettings _bgMix;
	std::array<float, 24> _spectrum{};

	std::thread _worker;
	std::function<void()> _onTrackFinished;
	std::function<void(QString)> _onError;

};

} // namespace BeyGram::Music
