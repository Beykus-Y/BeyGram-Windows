/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_audio_engine.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMetaObject>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <cmath>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif // Q_OS_WIN

namespace BeyGram::Music {
namespace {

constexpr auto kSampleRate = 48000;
constexpr auto kChannels = 2;
constexpr auto kWaveBuffers = 4;
constexpr auto kMaxCacheBytes = qint64(512) * 1024 * 1024;
constexpr auto kPi = 3.14159265358979323846;
constexpr std::array<double, 10> kEqFrequencies = {
	32.0, 64.0, 125.0, 250.0, 500.0,
	1000.0, 2000.0, 4000.0, 8000.0, 16000.0,
};

struct BiquadState {
	double b0 = 1.0, b1 = 0.0, b2 = 0.0;
	double a1 = 0.0, a2 = 0.0;
	double z1L = 0.0, z2L = 0.0;
	double z1R = 0.0, z2R = 0.0;

	void configurePeaking(double freq, double sampleRate, double gainDb) {
		if (std::abs(gainDb) < 0.05) {
			b0 = 1.0; b1 = 0.0; b2 = 0.0; a1 = 0.0; a2 = 0.0;
			return;
		}
		const auto a = std::pow(10.0, gainDb / 40.0);
		const auto w0 = 2.0 * kPi * freq / sampleRate;
		const auto alpha = std::sin(w0) / (2.0 * 1.41);
		const auto cosW0 = std::cos(w0);
		const auto a0 = 1.0 + alpha / a;
		b0 = (1.0 + alpha * a) / a0;
		b1 = (-2.0 * cosW0) / a0;
		b2 = (1.0 - alpha * a) / a0;
		a1 = (-2.0 * cosW0) / a0;
		a2 = (1.0 - alpha / a) / a0;
	}

	inline void processStereo(float &l, float &r) {
		const auto inL = static_cast<double>(l);
		const auto outL = b0 * inL + z1L;
		z1L = b1 * inL - a1 * outL + z2L;
		z2L = b2 * inL - a2 * outL;
		l = static_cast<float>(outL);

		const auto inR = static_cast<double>(r);
		const auto outR = b0 * inR + z1R;
		z1R = b1 * inR - a1 * outR + z2R;
		z2R = b2 * inR - a2 * outR;
		r = static_cast<float>(outR);
	}
};

struct FfmpegDeck {
	AVFormatContext *fmt = nullptr;
	AVCodecContext *ctx = nullptr;
	SwrContext *swr = nullptr;
	AVPacket *pkt = nullptr;
	AVFrame *frame = nullptr;
	int streamIdx = -1;
	qint64 durationMs = 0;

	bool open(const QString &localPath) {
		close();
		const auto utf8 = localPath.toUtf8();
		if (avformat_open_input(&fmt, utf8.constData(), nullptr, nullptr) < 0) {
			return false;
		}
		if (avformat_find_stream_info(fmt, nullptr) < 0) {
			close();
			return false;
		}
		const AVCodec *codec = nullptr;
		streamIdx = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
		if (streamIdx < 0 || !codec) {
			close();
			return false;
		}
		ctx = avcodec_alloc_context3(codec);
		avcodec_parameters_to_context(ctx, fmt->streams[streamIdx]->codecpar);
		if (avcodec_open2(ctx, codec, nullptr) < 0) {
			close();
			return false;
		}
		durationMs = (fmt->duration > 0)
			? (fmt->duration * 1000 / AV_TIME_BASE)
			: 0;
		AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
		swr_alloc_set_opts2(
			&swr,
			&outLayout,
			AV_SAMPLE_FMT_FLT,
			kSampleRate,
			&ctx->ch_layout,
			ctx->sample_fmt,
			ctx->sample_rate,
			0,
			nullptr);
		swr_init(swr);
		pkt = av_packet_alloc();
		frame = av_frame_alloc();
		return true;
	}

	bool readNextFloatChunk(std::vector<float> &outPcm, int &outFrames) {
		outFrames = 0;
		while (av_read_frame(fmt, pkt) >= 0) {
			if (pkt->stream_index != streamIdx) {
				av_packet_unref(pkt);
				continue;
			}
			const auto sent = avcodec_send_packet(ctx, pkt);
			av_packet_unref(pkt);
			if (sent < 0) {
				continue;
			}
			if (avcodec_receive_frame(ctx, frame) >= 0) {
				const auto maxOut = swr_get_out_samples(swr, frame->nb_samples);
				outPcm.resize(static_cast<size_t>(maxOut) * kChannels);
				uint8_t *outPtr = reinterpret_cast<uint8_t*>(outPcm.data());
				outFrames = swr_convert(
					swr,
					&outPtr,
					maxOut,
					const_cast<const uint8_t**>(frame->extended_data),
					frame->nb_samples);
				if (outFrames > 0) {
					return true;
				}
			}
		}
		return false;
	}

	void close() {
		if (frame) av_frame_free(&frame);
		if (pkt) av_packet_free(&pkt);
		if (swr) swr_free(&swr);
		if (ctx) avcodec_free_context(&ctx);
		if (fmt) avformat_close_input(&fmt);
		streamIdx = -1;
		durationMs = 0;
	}
};

[[nodiscard]] double ComputeFrameRmsDb(
		const float *stereoSamples,
		int frameCount) {
	if (frameCount <= 0) {
		return -96.0;
	}
	double sumSq = 0.0;
	for (int i = 0; i < frameCount; ++i) {
		const auto mono = 0.5 * (stereoSamples[i * 2] + stereoSamples[i * 2 + 1]);
		sumSq += mono * mono;
	}
	const auto rms = std::sqrt(sumSq / frameCount);
	return (rms > 1e-6) ? (20.0 * std::log10(rms)) : -96.0;
}

void UpdateSpectrumFromPcm(
		const float *stereoSamples,
		int frameCount,
		std::array<float, 24> &outSpectrum) {
	if (frameCount <= 0) {
		return;
	}
	const auto step = std::max(1, frameCount / 24);
	for (int b = 0; b < 24; ++b) {
		const auto start = b * step;
		const auto end = std::min(frameCount, start + step);
		double sumSq = 0.0;
		int cnt = 0;
		for (int i = start; i < end; ++i) {
			const auto mono = 0.5f * (stereoSamples[i * 2] + stereoSamples[i * 2 + 1]);
			sumSq += mono * mono;
			++cnt;
		}
		const auto rms = (cnt > 0) ? std::sqrt(sumSq / cnt) : 0.0;
		const auto level = static_cast<float>(std::clamp(rms * 3.2, 0.0, 1.0));
		outSpectrum[b] = outSpectrum[b] * 0.65f + level * 0.35f;
	}
}

} // namespace

BeyGramAudioEngine::BeyGramAudioEngine(QObject *parent)
: QObject(parent) {
}

BeyGramAudioEngine::~BeyGramAudioEngine() {
	stop();
}

void BeyGramAudioEngine::setCacheDir(const QString &cacheDir) {
	_cacheDir = cacheDir;
}

QString BeyGramAudioEngine::cacheFilePathFor(
		const QString &trackId,
		const QString &url) const {
	const auto hash = QString::fromLatin1(
		QCryptographicHash::hash(
			(trackId + QLatin1Char('|') + url).toUtf8(),
			QCryptographicHash::Sha256).toHex().left(24));
	return QDir(_cacheDir).filePath(hash + u".audio"_q);
}

void BeyGramAudioEngine::cancelActiveDownload() {
	if (_activeDownload) {
		_activeDownload->abort();
		_activeDownload->deleteLater();
		_activeDownload = nullptr;
	}
}

void BeyGramAudioEngine::enforceCacheLimit() const {
	if (_cacheDir.isEmpty()) {
		return;
	}
	QDir dir(_cacheDir);
	auto entries = dir.entryInfoList(
		{ u"*.audio"_q },
		QDir::Files,
		QDir::Time | QDir::Reversed); // oldest first
	qint64 totalBytes = 0;
	for (const auto &fi : entries) {
		totalBytes += fi.size();
	}
	for (const auto &fi : entries) {
		if (totalBytes <= kMaxCacheBytes) {
			break;
		}
		totalBytes -= fi.size();
		QFile::remove(fi.absoluteFilePath());
	}
}

void BeyGramAudioEngine::playSource(
		const QString &trackId,
		const QString &pathOrUrl,
		bool smartPreview) {
	stop();
	if (pathOrUrl.isEmpty()) {
		return;
	}
	const auto parsed = QUrl(pathOrUrl);
	if (parsed.scheme().startsWith(u"http"_q)) {
		if (!_cacheDir.isEmpty()) {
			QDir().mkpath(_cacheDir);
			const auto cached = cacheFilePathFor(trackId, pathOrUrl);
			if (QFileInfo::exists(cached) && QFileInfo(cached).size() > 4096) {
				startDecodeThread(cached, smartPreview);
				return;
			}
			QNetworkRequest req(parsed);
			req.setRawHeader("User-Agent", "BeyGram-Windows/2.0");
			auto *reply = _nam.get(req);
			_activeDownload = reply;
			QObject::connect(reply, &QNetworkReply::finished, this, [=] {
				if (_activeDownload == reply) {
					_activeDownload = nullptr;
				}
				const auto aborted = (reply->error() == QNetworkReply::OperationCanceledError);
				const auto data = reply->readAll();
				const auto ok = (reply->error() == QNetworkReply::NoError);
				const auto err = reply->errorString();
				reply->deleteLater();
				if (aborted) {
					return;
				}
				if (!ok || data.isEmpty()) {
					if (_onError) {
						_onError(err);
					}
					return;
				}
				QFile out(cached);
				if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
					out.write(data);
					out.close();
					enforceCacheLimit();
					startDecodeThread(cached, smartPreview);
				}
			});
			return;
		}
	}
	startDecodeThread(pathOrUrl, smartPreview);
}

void BeyGramAudioEngine::pause() {
	_paused.store(true);
	_playing.store(false);
}

void BeyGramAudioEngine::resume() {
	_paused.store(false);
	_playing.store(true);
}

void BeyGramAudioEngine::stop() {
	cancelActiveDownload();
	stopDecodeThread();
	_playing.store(false);
	_paused.store(false);
	_positionMs.store(0);
	std::lock_guard<std::mutex> lock(_dspMutex);
	_spectrum.fill(0.0f);
}

void BeyGramAudioEngine::seekMs(qint64 positionMs) {
	_seekRequestMs.store(std::max<qint64>(0, positionMs));
}

void BeyGramAudioEngine::setVolume(double volume01) {
	_volume.store(std::clamp(volume01, 0.0, 1.0));
}

void BeyGramAudioEngine::setDuckingFactor(double factor01) {
	_ducking.store(std::clamp(factor01, 0.1, 1.0));
}

void BeyGramAudioEngine::crossfadeToSource(
		const QString &trackId,
		const QString &pathOrUrl,
		int crossfadeMs) {
	if (!_playing.load() || crossfadeMs <= 0) {
		playSource(trackId, pathOrUrl, false);
		return;
	}
	const auto parsed = QUrl(pathOrUrl);
	if (parsed.scheme().startsWith(u"http"_q)) {
		const auto cached = cacheFilePathFor(trackId, pathOrUrl);
		if (!QFileInfo::exists(cached)) {
			playSource(trackId, pathOrUrl, false);
			return;
		}
		std::lock_guard<std::mutex> lock(_crossfadeMutex);
		_incomingDeckPath = cached;
		_incomingCrossfadeMs = crossfadeMs;
		return;
	}
	std::lock_guard<std::mutex> lock(_crossfadeMutex);
	_incomingDeckPath = pathOrUrl;
	_incomingCrossfadeMs = crossfadeMs;
}

void BeyGramAudioEngine::setEqualizer(const EqualizerSettings &eq) {
	{
		std::lock_guard<std::mutex> lock(_dspMutex);
		_eq = eq;
	}
	_eqGeneration.fetch_add(1);
}

void BeyGramAudioEngine::setBgMix(const BgMixSettings &mix) {
	std::lock_guard<std::mutex> lock(_dspMutex);
	_bgMix = mix;
}

std::array<float, 24> BeyGramAudioEngine::spectrum24() const {
	std::lock_guard<std::mutex> lock(_dspMutex);
	return _spectrum;
}

void BeyGramAudioEngine::setOnTrackFinished(std::function<void()> cb) {
	_onTrackFinished = std::move(cb);
}

void BeyGramAudioEngine::setOnError(std::function<void(QString)> cb) {
	_onError = std::move(cb);
}

void BeyGramAudioEngine::stopDecodeThread() {
	_stopRequested.store(true);
	if (_worker.joinable()) {
		_worker.join();
	}
	_stopRequested.store(false);
}

void BeyGramAudioEngine::startDecodeThread(
		const QString &localPath,
		bool smartPreview) {
	stopDecodeThread();
	_paused.store(false);
	_playing.store(true);
	_positionMs.store(0);

	_worker = std::thread([this, localPath, smartPreview] {
		AVFormatContext *fmt = nullptr;
		const auto utf8 = localPath.toUtf8();
		if (avformat_open_input(&fmt, utf8.constData(), nullptr, nullptr) < 0) {
			QMetaObject::invokeMethod(this, [this] {
				if (_onError) _onError(u"Failed to open audio stream"_q);
			}, Qt::QueuedConnection);
			_playing.store(false);
			return;
		}
		if (avformat_find_stream_info(fmt, nullptr) < 0) {
			avformat_close_input(&fmt);
			_playing.store(false);
			return;
		}

		const AVCodec *codec = nullptr;
		const auto streamIdx = av_find_best_stream(
			fmt,
			AVMEDIA_TYPE_AUDIO,
			-1,
			-1,
			&codec,
			0);
		if (streamIdx < 0 || !codec) {
			avformat_close_input(&fmt);
			_playing.store(false);
			return;
		}

		auto *ctx = avcodec_alloc_context3(codec);
		avcodec_parameters_to_context(ctx, fmt->streams[streamIdx]->codecpar);
		if (avcodec_open2(ctx, codec, nullptr) < 0) {
			avcodec_free_context(&ctx);
			avformat_close_input(&fmt);
			_playing.store(false);
			return;
		}

		const auto durationMs = (fmt->duration > 0)
			? (fmt->duration * 1000 / AV_TIME_BASE)
			: 0;
		_durationMs.store(durationMs);

		const qint64 previewStartMs = (smartPreview && durationMs > 45000)
			? (durationMs * 30 / 100)
			: 0;
		if (previewStartMs > 0) {
			av_seek_frame(
				fmt,
				-1,
				(previewStartMs / 1000) * AV_TIME_BASE,
				AVSEEK_FLAG_BACKWARD);
			_positionMs.store(previewStartMs);
		}

		SwrContext *swr = nullptr;
		AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
		swr_alloc_set_opts2(
			&swr,
			&outLayout,
			AV_SAMPLE_FMT_FLT,
			kSampleRate,
			&ctx->ch_layout,
			ctx->sample_fmt,
			ctx->sample_rate,
			0,
			nullptr);
		swr_init(swr);

#ifdef Q_OS_WIN
		HANDLE waveEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
		HWAVEOUT hWaveOut = nullptr;
		WAVEFORMATEX wfx{};
		wfx.wFormatTag = WAVE_FORMAT_PCM;
		wfx.nChannels = kChannels;
		wfx.nSamplesPerSec = kSampleRate;
		wfx.wBitsPerSample = 16;
		wfx.nBlockAlign = (wfx.nChannels * wfx.wBitsPerSample) / 8;
		wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
		::waveOutOpen(
			&hWaveOut,
			WAVE_MAPPER,
			&wfx,
			reinterpret_cast<DWORD_PTR>(waveEvent),
			0,
			CALLBACK_EVENT);
		std::array<WAVEHDR, kWaveBuffers> ringHeaders{};
		std::array<std::vector<int16_t>, kWaveBuffers> ringData{};
		int ringCursor = 0;
#endif // Q_OS_WIN

		std::array<BiquadState, 10> eqFilters;
		uint64_t appliedEqGen = 0;
		bool eqEnabled = false;
		FfmpegDeck deckB;
		bool deckBActive = false;
		int deckBCrossfadeMs = 0;
		qint64 deckBElapsedMs = 0;
		std::vector<float> deckBPcm;
		AVPacket *pkt = av_packet_alloc();
		AVFrame *frame = av_frame_alloc();
		bool finishedNaturally = false;

		while (!_stopRequested.load()) {
			if (_paused.load()) {
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
				continue;
			}
			const auto seekMs = _seekRequestMs.exchange(-1);
			if (seekMs >= 0) {
				av_seek_frame(
					fmt,
					-1,
					seekMs * (AV_TIME_BASE / 1000),
					AVSEEK_FLAG_BACKWARD);
				avcodec_flush_buffers(ctx);
				_positionMs.store(seekMs);
			}

			if (av_read_frame(fmt, pkt) < 0) {
				finishedNaturally = true;
				break;
			}
			if (pkt->stream_index != streamIdx) {
				av_packet_unref(pkt);
				continue;
			}
			if (avcodec_send_packet(ctx, pkt) >= 0) {
				while (avcodec_receive_frame(ctx, frame) >= 0 && !_stopRequested.load()) {
					const auto outSamples = swr_get_out_samples(swr, frame->nb_samples);
					std::vector<float> floatPcm(static_cast<size_t>(outSamples) * kChannels);
					uint8_t *outPtr = reinterpret_cast<uint8_t*>(floatPcm.data());
					const auto converted = swr_convert(
						swr,
						&outPtr,
						outSamples,
						const_cast<const uint8_t**>(frame->extended_data),
						frame->nb_samples);
					if (converted <= 0) {
						continue;
					}

					const auto curGen = _eqGeneration.load();
					BgMixSettings mixCopy;
					{
						std::lock_guard<std::mutex> lock(_dspMutex);
						mixCopy = _bgMix;
						if (curGen != appliedEqGen) {
							eqEnabled = _eq.enabled;
							if (eqEnabled) {
								for (int b = 0; b < 10; ++b) {
									eqFilters[b].configurePeaking(
										kEqFrequencies[b],
										kSampleRate,
										_eq.bandsDb[b]);
								}
							}
							appliedEqGen = curGen;
						}
					}

					const auto curPos = _positionMs.load();
					const auto chunkMs = (converted * 1000) / kSampleRate;

					// Check for incoming Deck B crossfade request (true Dual-Deck BG Mix).
					if (!deckBActive) {
						QString incomingPath;
						int incomingMs = 0;
						{
							std::lock_guard<std::mutex> lock(_crossfadeMutex);
							if (!_incomingDeckPath.isEmpty()) {
								incomingPath = std::move(_incomingDeckPath);
								incomingMs = _incomingCrossfadeMs;
								_incomingDeckPath.clear();
							}
						}
						if (!incomingPath.isEmpty() && deckB.open(incomingPath)) {
							deckBActive = true;
							deckBCrossfadeMs = std::max(500, incomingMs);
							deckBElapsedMs = 0;
						}
					}

					if (deckBActive) {
						int bFrames = 0;
						if (deckB.readNextFloatChunk(deckBPcm, bFrames) && bFrames > 0) {
							const auto t = std::clamp(
								static_cast<double>(deckBElapsedMs) / deckBCrossfadeMs,
								0.0,
								1.0);
							const auto gainA = static_cast<float>(std::cos(t * (kPi * 0.5)));
							const auto gainB = static_cast<float>(std::sin(t * (kPi * 0.5)));
							const auto mixFrames = std::min(converted, bFrames);
							for (int i = 0; i < mixFrames; ++i) {
								floatPcm[i * 2] = floatPcm[i * 2] * gainA + deckBPcm[i * 2] * gainB;
								floatPcm[i * 2 + 1] = floatPcm[i * 2 + 1] * gainA + deckBPcm[i * 2 + 1] * gainB;
							}
							deckBElapsedMs += chunkMs;
						} else {
							deckB.close();
							deckBActive = false;
						}
					}

					// Equal-power fade-in/fade-out envelope for BG Mix & Smart Preview.
					double mixGain = 1.0;
					if (mixCopy.enabled && mixCopy.crossfadeMs > 0) {
						if (curPos - previewStartMs < 800) {
							const auto t = std::clamp(
								static_cast<double>(curPos - previewStartMs) / 800.0,
								0.0,
								1.0);
							mixGain = std::sin(t * (kPi * 0.5));
						} else if (durationMs > mixCopy.crossfadeMs
							&& curPos > durationMs - mixCopy.crossfadeMs) {
							const auto rem = std::max<qint64>(0, durationMs - curPos);
							const auto t = std::clamp(
								static_cast<double>(rem) / mixCopy.crossfadeMs,
								0.0,
								1.0);
							mixGain = std::sin(t * (kPi * 0.5));
						}
					}

					const auto vol = static_cast<float>(
						_volume.load() * _ducking.load() * mixGain);
					std::vector<int16_t> pcm16(static_cast<size_t>(converted) * kChannels);
					for (int i = 0; i < converted; ++i) {
						auto l = floatPcm[i * 2];
						auto r = floatPcm[i * 2 + 1];
						if (eqEnabled) {
							for (int b = 0; b < 10; ++b) {
								eqFilters[b].processStereo(l, r);
							}
						}
						l = std::clamp(l * vol, -1.0f, 1.0f);
						r = std::clamp(r * vol, -1.0f, 1.0f);
						floatPcm[i * 2] = l;
						floatPcm[i * 2 + 1] = r;
						pcm16[i * 2] = static_cast<int16_t>(l * 32767.0f);
						pcm16[i * 2 + 1] = static_cast<int16_t>(r * 32767.0f);
					}

					{
						std::lock_guard<std::mutex> lock(_dspMutex);
						UpdateSpectrumFromPcm(floatPcm.data(), converted, _spectrum);
					}

					_positionMs.fetch_add(chunkMs);

					// BG Mix Smart Preview 30s chorus window cutoff.
					if (smartPreview && _positionMs.load() > previewStartMs + 30000) {
						finishedNaturally = true;
						_stopRequested.store(true);
					}
					// BG Mix trailing silence skip near track end using real dB RMS.
					if (mixCopy.enabled && mixCopy.trimSilence
						&& durationMs > 6000
						&& _positionMs.load() > durationMs - mixCopy.crossfadeMs) {
						const auto rmsDb = ComputeFrameRmsDb(floatPcm.data(), converted);
						if (rmsDb < mixCopy.silenceThresholdDb) {
							finishedNaturally = true;
							_stopRequested.store(true);
						}
					}

#ifdef Q_OS_WIN
					if (hWaveOut && !pcm16.empty()) {
						auto &hdr = ringHeaders[ringCursor];
						if (hdr.dwFlags & WHDR_PREPARED) {
							while ((hdr.dwFlags & WHDR_DONE) == 0 && !_stopRequested.load()) {
								::WaitForSingleObject(waveEvent, 15);
							}
							::waveOutUnprepareHeader(hWaveOut, &hdr, sizeof(hdr));
						}
						ringData[ringCursor] = std::move(pcm16);
						hdr = {};
						hdr.lpData = reinterpret_cast<LPSTR>(ringData[ringCursor].data());
						hdr.dwBufferLength = static_cast<DWORD>(
							ringData[ringCursor].size() * sizeof(int16_t));
						::waveOutPrepareHeader(hWaveOut, &hdr, sizeof(hdr));
						::waveOutWrite(hWaveOut, &hdr, sizeof(hdr));
						ringCursor = (ringCursor + 1) % kWaveBuffers;
					}
#endif // Q_OS_WIN
				}
			}
			av_packet_unref(pkt);
		}

#ifdef Q_OS_WIN
		if (hWaveOut) {
			::waveOutReset(hWaveOut);
			for (auto &hdr : ringHeaders) {
				if (hdr.dwFlags & WHDR_PREPARED) {
					::waveOutUnprepareHeader(hWaveOut, &hdr, sizeof(hdr));
				}
			}
			::waveOutClose(hWaveOut);
		}
		if (waveEvent) {
			::CloseHandle(waveEvent);
		}
#endif // Q_OS_WIN
		deckB.close();
		av_frame_free(&frame);
		av_packet_free(&pkt);
		swr_free(&swr);
		avcodec_free_context(&ctx);
		avformat_close_input(&fmt);

		_playing.store(false);
		if (finishedNaturally) {
			QMetaObject::invokeMethod(this, [this] {
				if (_onTrackFinished) {
					_onTrackFinished();
				}
			}, Qt::QueuedConnection);
		}
	});
}

} // namespace BeyGram::Music
