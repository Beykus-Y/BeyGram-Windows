/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_music_model.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRandomGenerator>

#include <algorithm>

namespace BeyGram::Music {
namespace {

constexpr auto kMaxHistoryItems = 100;

[[nodiscard]] QJsonObject TrackToJson(const MusicTrackItem &t) {
	QJsonObject o;
	o.insert(u"id"_q, t.id);
	o.insert(u"source"_q, static_cast<int>(t.source));
	o.insert(u"title"_q, t.title);
	o.insert(u"artist"_q, t.artist);
	o.insert(u"album"_q, t.album);
	o.insert(u"artwork"_q, t.artworkUrl);
	o.insert(u"stream"_q, t.streamOrPath);
	o.insert(u"duration"_q, t.durationMs);
	o.insert(u"liked"_q, t.liked);
	return o;
}

[[nodiscard]] MusicTrackItem TrackFromJson(const QJsonObject &o) {
	MusicTrackItem t;
	t.id = o.value(u"id"_q).toString();
	t.source = static_cast<TrackSource>(o.value(u"source"_q).toInt());
	t.title = o.value(u"title"_q).toString();
	t.artist = o.value(u"artist"_q).toString();
	t.album = o.value(u"album"_q).toString();
	t.artworkUrl = o.value(u"artwork"_q).toString();
	t.streamOrPath = o.value(u"stream"_q).toString();
	t.durationMs = o.value(u"duration"_q).toInteger();
	t.liked = o.value(u"liked"_q).toBool();
	return t;
}

} // namespace

BeyGramMusicModel::BeyGramMusicModel(QObject *parent)
: QObject(parent) {
}

void BeyGramMusicModel::setStorageDir(const QString &tdataDir) {
	_tdataDir = tdataDir;
}

void BeyGramMusicModel::loadState() {
	if (_tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(_tdataDir).filePath(u"beygram-music-state.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		return;
	}
	const auto obj = doc.object();
	_volume = std::clamp(obj.value(u"volume"_q).toDouble(0.85), 0.0, 1.0);
	_shuffle = obj.value(u"shuffle"_q).toBool(false);
	_repeat = static_cast<RepeatMode>(obj.value(u"repeat"_q).toInt(0));
	_smartPreview = obj.value(u"smart_preview"_q).toBool(false);
	_currentIndex = obj.value(u"current_index"_q).toInt(-1);
	_positionMs = obj.value(u"position_ms"_q).toInteger(0);

	_queue.clear();
	for (const auto &v : obj.value(u"queue"_q).toArray()) {
		_queue.push_back(TrackFromJson(v.toObject()));
	}
	_history.clear();
	for (const auto &v : obj.value(u"history"_q).toArray()) {
		_history.push_back(TrackFromJson(v.toObject()));
	}

	const auto mix = obj.value(u"bg_mix"_q).toObject();
	if (!mix.isEmpty()) {
		_bgMix.enabled = mix.value(u"enabled"_q).toBool(true);
		_bgMix.crossfadeMs = std::clamp(mix.value(u"crossfade_ms"_q).toInt(4500), 0, 12000);
		_bgMix.trimSilence = mix.value(u"trim_silence"_q).toBool(true);
		_bgMix.duckOnVoiceOrVideoCapture = mix.value(u"duck_on_capture"_q).toBool(false);
		_bgMix.duckFactor = std::clamp(mix.value(u"duck_factor"_q).toDouble(0.35), 0.1, 1.0);
	}

	const auto eq = obj.value(u"equalizer"_q).toObject();
	if (!eq.isEmpty()) {
		_eq.enabled = eq.value(u"enabled"_q).toBool(false);
		_eq.preset = static_cast<EqPreset>(eq.value(u"preset"_q).toInt(0));
		const auto bands = eq.value(u"bands"_q).toArray();
		for (int i = 0; i < std::min<int>(10, bands.size()); ++i) {
			_eq.bandsDb[i] = std::clamp(bands[i].toDouble(), -12.0, 12.0);
		}
	}
}

void BeyGramMusicModel::saveState() const {
	if (_tdataDir.isEmpty()) {
		return;
	}
	QDir().mkpath(_tdataDir);
	QFile file(QDir(_tdataDir).filePath(u"beygram-music-state.json"_q));
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return;
	}
	QJsonObject obj;
	obj.insert(u"volume"_q, _volume);
	obj.insert(u"shuffle"_q, _shuffle);
	obj.insert(u"repeat"_q, static_cast<int>(_repeat));
	obj.insert(u"smart_preview"_q, _smartPreview);
	obj.insert(u"current_index"_q, _currentIndex);
	obj.insert(u"position_ms"_q, _positionMs);

	QJsonArray qArr;
	for (const auto &t : _queue) {
		qArr.append(TrackToJson(t));
	}
	obj.insert(u"queue"_q, qArr);

	QJsonArray hArr;
	for (const auto &t : _history) {
		hArr.append(TrackToJson(t));
	}
	obj.insert(u"history"_q, hArr);

	QJsonObject mix;
	mix.insert(u"enabled"_q, _bgMix.enabled);
	mix.insert(u"crossfade_ms"_q, _bgMix.crossfadeMs);
	mix.insert(u"trim_silence"_q, _bgMix.trimSilence);
	mix.insert(u"duck_on_capture"_q, _bgMix.duckOnVoiceOrVideoCapture);
	mix.insert(u"duck_factor"_q, _bgMix.duckFactor);
	obj.insert(u"bg_mix"_q, mix);

	QJsonObject eq;
	eq.insert(u"enabled"_q, _eq.enabled);
	eq.insert(u"preset"_q, static_cast<int>(_eq.preset));
	QJsonArray bands;
	for (const auto b : _eq.bandsDb) {
		bands.append(b);
	}
	eq.insert(u"bands"_q, bands);
	obj.insert(u"equalizer"_q, eq);

	file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void BeyGramMusicModel::setQueue(
		std::vector<MusicTrackItem> tracks,
		int startIndex) {
	_queue = std::move(tracks);
	if (_queue.empty()) {
		_currentIndex = -1;
		_playing = false;
		_positionMs = 0;
	} else {
		_currentIndex = std::clamp(
			startIndex,
			0,
			static_cast<int>(_queue.size()) - 1);
		_positionMs = 0;
		_playing = true;
		recordHistory(_queue[_currentIndex]);
	}
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::enqueueNext(MusicTrackItem track) {
	if (_queue.empty() || _currentIndex < 0) {
		_queue.push_back(std::move(track));
		_currentIndex = 0;
	} else {
		_queue.insert(
			_queue.begin() + _currentIndex + 1,
			std::move(track));
	}
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::playIndex(int index) {
	if (index < 0 || index >= static_cast<int>(_queue.size())) {
		return;
	}
	_currentIndex = index;
	_positionMs = 0;
	_playing = true;
	recordHistory(_queue[_currentIndex]);
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::next() {
	if (_queue.empty()) {
		return;
	}
	if (_repeat == RepeatMode::One) {
		_positionMs = 0;
		_playing = true;
		return;
	}
	if (_shuffle && _queue.size() > 1) {
		int picked = _currentIndex;
		while (picked == _currentIndex) {
			picked = QRandomGenerator::global()->bounded(
				static_cast<int>(_queue.size()));
		}
		playIndex(picked);
		return;
	}
	if (_currentIndex + 1 < static_cast<int>(_queue.size())) {
		playIndex(_currentIndex + 1);
	} else if (_repeat == RepeatMode::All) {
		playIndex(0);
	} else {
		_playing = false;
	}
}

void BeyGramMusicModel::previous() {
	if (_queue.empty()) {
		return;
	}
	if (_positionMs > 3000) {
		_positionMs = 0;
		return;
	}
	if (_currentIndex > 0) {
		playIndex(_currentIndex - 1);
	} else if (_repeat == RepeatMode::All) {
		playIndex(static_cast<int>(_queue.size()) - 1);
	} else {
		_positionMs = 0;
	}
}

void BeyGramMusicModel::setPlaying(bool playing) {
	_playing = playing;
}

void BeyGramMusicModel::setPositionMs(qint64 posMs) {
	_positionMs = std::max<qint64>(0, posMs);
}

void BeyGramMusicModel::setVolume(double volume01) {
	_volume = std::clamp(volume01, 0.0, 1.0);
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::setShuffle(bool shuffle) {
	_shuffle = shuffle;
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::setRepeat(RepeatMode mode) {
	_repeat = mode;
	saveState();
	_stateChanges.fire({});
}

const MusicTrackItem *BeyGramMusicModel::currentTrack() const {
	if (_currentIndex < 0
		|| _currentIndex >= static_cast<int>(_queue.size())) {
		return nullptr;
	}
	return &_queue[_currentIndex];
}

void BeyGramMusicModel::setBgMix(const BgMixSettings &mix) {
	_bgMix = mix;
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::setEqualizer(const EqualizerSettings &eq) {
	_eq = eq;
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::applyEqPreset(EqPreset preset) {
	_eq.preset = preset;
	switch (preset) {
	case EqPreset::Flat:
		_eq.bandsDb = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		break;
	case EqPreset::BassBoost:
		_eq.bandsDb = { 6, 5, 4, 2, 0, 0, 0, 1, 2, 2 };
		break;
	case EqPreset::Vocal:
		_eq.bandsDb = { -2, -1, 0, 2, 4, 4, 3, 1, 0, -1 };
		break;
	case EqPreset::Electronic:
		_eq.bandsDb = { 5, 4, 2, 0, -1, 1, 3, 4, 5, 4 };
		break;
	case EqPreset::Rock:
		_eq.bandsDb = { 4, 3, 1, -1, -1, 1, 3, 4, 4, 3 };
		break;
	case EqPreset::Acoustic:
		_eq.bandsDb = { 3, 2, 1, 1, 2, 1, 2, 3, 2, 1 };
		break;
	case EqPreset::Custom:
		break;
	}
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::setSmartPreviewEnabled(bool enabled) {
	_smartPreview = enabled;
	saveState();
	_stateChanges.fire({});
}

void BeyGramMusicModel::setProfileMusic(const ProfileMusicEntry &entry) {
	_profileMusic = entry;
}

rpl::producer<> BeyGramMusicModel::stateChanges() const {
	return _stateChanges.events();
}

void BeyGramMusicModel::recordHistory(const MusicTrackItem &track) {
	_history.erase(
		std::remove_if(
			_history.begin(),
			_history.end(),
			[&](const MusicTrackItem &existing) {
				return existing.id == track.id && existing.source == track.source;
			}),
		_history.end());
	_history.insert(_history.begin(), track);
	if (_history.size() > kMaxHistoryItems) {
		_history.resize(kMaxHistoryItems);
	}
}

} // namespace BeyGram::Music
