/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <rpl/event_stream.h>
#include <rpl/producer.h>

#include <array>
#include <vector>

namespace BeyGram::Music {

enum class TrackSource {
	Telegram,
	YandexMusic,
	LocalFile,
};

enum class RepeatMode {
	Off,
	All,
	One,
};

enum class EqPreset {
	Flat,
	BassBoost,
	Vocal,
	Electronic,
	Rock,
	Acoustic,
	Custom,
};

struct MusicTrackItem {
	QString id;
	TrackSource source = TrackSource::Telegram;
	QString title;
	QString artist;
	QString album;
	QString artworkUrl;
	QString streamOrPath;
	qint64 durationMs = 0;
	bool liked = false;
	bool smartPreviewOnly = false;
};

struct BgMixSettings {
	bool enabled = true;
	int crossfadeMs = 4500;
	bool trimSilence = true;
	double silenceThresholdDb = -48.0;
	bool duckOnVoiceOrVideoCapture = false;
	double duckFactor = 0.35;
};

struct EqualizerSettings {
	bool enabled = false;
	EqPreset preset = EqPreset::Flat;
	// 10 bands: 32, 64, 125, 250, 500, 1k, 2k, 4k, 8k, 16k Hz (-12..+12 dB)
	std::array<double, 10> bandsDb = {};
};

struct ProfileMusicEntry {
	QString trackId;
	QString title;
	QString artist;
	TrackSource source = TrackSource::YandexMusic;
};

class BeyGramMusicModel final : public QObject {
public:
	explicit BeyGramMusicModel(QObject *parent = nullptr);

	void setStorageDir(const QString &tdataDir);
	void loadState();
	void saveState() const;

	// Queue & Playback
	void setQueue(std::vector<MusicTrackItem> tracks, int startIndex = 0);
	void enqueueNext(MusicTrackItem track);
	void playIndex(int index);
	void next();
	void previous();
	void setPlaying(bool playing);
	void setPositionMs(qint64 posMs);
	void setVolume(double volume01);
	void setShuffle(bool shuffle);
	void setRepeat(RepeatMode mode);

	[[nodiscard]] bool isPlaying() const { return _playing; }
	[[nodiscard]] qint64 positionMs() const { return _positionMs; }
	[[nodiscard]] double volume() const { return _volume; }
	[[nodiscard]] bool shuffle() const { return _shuffle; }
	[[nodiscard]] RepeatMode repeat() const { return _repeat; }
	[[nodiscard]] int currentIndex() const { return _currentIndex; }
	[[nodiscard]] const std::vector<MusicTrackItem> &queue() const { return _queue; }
	[[nodiscard]] const std::vector<MusicTrackItem> &history() const { return _history; }
	[[nodiscard]] const MusicTrackItem *currentTrack() const;

	// BG Mix, Equalizer, Smart Preview & Profile Music
	void setBgMix(const BgMixSettings &mix);
	[[nodiscard]] const BgMixSettings &bgMix() const { return _bgMix; }

	void setEqualizer(const EqualizerSettings &eq);
	void applyEqPreset(EqPreset preset);
	[[nodiscard]] const EqualizerSettings &equalizer() const { return _eq; }

	void setSmartPreviewEnabled(bool enabled);
	[[nodiscard]] bool smartPreviewEnabled() const { return _smartPreview; }

	void setProfileMusic(const ProfileMusicEntry &entry);
	[[nodiscard]] const ProfileMusicEntry &profileMusic() const { return _profileMusic; }

	[[nodiscard]] rpl::producer<> stateChanges() const;

private:
	void recordHistory(const MusicTrackItem &track);

	QString _tdataDir;
	std::vector<MusicTrackItem> _queue;
	std::vector<MusicTrackItem> _history;
	int _currentIndex = -1;
	bool _playing = false;
	qint64 _positionMs = 0;
	double _volume = 0.85;
	bool _shuffle = false;
	RepeatMode _repeat = RepeatMode::Off;
	bool _smartPreview = false;
	BgMixSettings _bgMix;
	EqualizerSettings _eq;
	ProfileMusicEntry _profileMusic;
	mutable rpl::event_stream<> _stateChanges;

};

} // namespace BeyGram::Music
