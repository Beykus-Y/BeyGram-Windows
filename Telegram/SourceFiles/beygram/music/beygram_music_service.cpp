/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_music_service.h"

#include "beygram/music/beygram_music_player_widget.h"
#include "lang/lang_keys.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_glass.h"
#include "styles/style_window.h"

namespace BeyGram::Music {

BeyGramMusicService &BeyGramMusicService::Instance() {
	static BeyGramMusicService instance;
	return instance;
}

BeyGramMusicService::BeyGramMusicService()
: _model(this)
, _audio(this)
, _yandex(this)
, _lyricsEngine(this)
, _smtc(this) {
}

void BeyGramMusicService::initialize(const QString &tdataDir) {
	if (_initialized) {
		return;
	}
	_initialized = true;
	_tdataDir = tdataDir;

	_model.setStorageDir(_tdataDir);
	_model.loadState();
	_audio.setCacheDir(_tdataDir + u"/beygram_music_cache"_q);
	_audio.setVolume(_model.volume());
	_audio.setEqualizer(_model.equalizer());
	_audio.setBgMix(_model.bgMix());
	_audio.setOnTrackFinished([this] {
		next();
	});
	_yandex.loadSession(_tdataDir);

	_smtc.setCallbacks(
		[this] { togglePlayPause(); },
		[this] { next(); },
		[this] { previous(); },
		[this] { stop(); });
	_smtc.installGlobalMediaKeys();
}

void BeyGramMusicService::shutdown() {
	_audio.stop();
	_model.saveState();
	_smtc.clearMetadata();
	_smtc.uninstallGlobalMediaKeys();
	if (_window) {
		_window->close();
	}
}

void BeyGramMusicService::openPlayerWindow() {
	if (!_window) {
		_window = new BeyGramMusicPlayerWidget(_tdataDir);
		_window->setAttribute(Qt::WA_DeleteOnClose, true);
		_window->setWindowTitle(tr::lng_beygram_menu_music(tr::now));
		_window->resize(620, 740);
		_smtc.attachWindow(_window);
	}
	const auto &profile = Ui::BeyGram::CurrentDesignProfile();
	const auto dark = (st::windowBg->c.lightness() < 128);
	Ui::BeyGram::ApplyWindowBackdrop(
		_window,
		profile.style,
		profile.glassQuality,
		dark);
	_window->show();
	_window->raise();
	_window->activateWindow();
}

void BeyGramMusicService::playCurrentTrack() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_audio.stop();
		syncSmtc();
		return;
	}
	if (track->source == TrackSource::YandexMusic
		&& track->streamOrPath.isEmpty()
		&& _yandex.isAuthenticated()) {
		const auto id = track->id;
		const auto preview = _model.smartPreviewEnabled();
		const auto mix = _model.bgMix();
		_yandex.resolveStreamUrl(
			id,
			[this, id, preview, mix](QString url, YandexApiError err) {
				if (err.ok() && !url.isEmpty()) {
					if (mix.enabled && _audio.isPlaying() && !preview) {
						_audio.crossfadeToSource(id, url, mix.crossfadeMs);
					} else {
						_audio.playSource(id, url, preview);
					}
					syncSmtc();
				}
			});
	} else if (!track->streamOrPath.isEmpty()) {
		_audio.playSource(
			track->id,
			track->streamOrPath,
			_model.smartPreviewEnabled());
	}
	refreshLyricsForCurrentTrack();
	syncSmtc();
}

void BeyGramMusicService::togglePlayPause() {
	if (_model.isPlaying()) {
		_audio.pause();
		_model.setPlaying(false);
	} else {
		if (_audio.durationMs() > 0) {
			_audio.resume();
		} else {
			playCurrentTrack();
		}
		_model.setPlaying(true);
	}
	syncSmtc();
}

void BeyGramMusicService::next() {
	_model.next();
	playCurrentTrack();
}

void BeyGramMusicService::previous() {
	_model.previous();
	playCurrentTrack();
}

void BeyGramMusicService::stop() {
	_audio.stop();
	_model.setPlaying(false);
	_model.setPositionMs(0);
	syncSmtc();
}

void BeyGramMusicService::playProfileMusic(const ProfileMusicEntry &entry) {
	if (entry.trackId.isEmpty()) {
		return;
	}
	_model.setProfileMusic(entry);
	_model.setQueue({ {
		entry.trackId,
		entry.source,
		entry.title,
		entry.artist,
		QString(),
		QString(),
		QString(),
		0,
		false,
		false,
	} }, 0);
	playCurrentTrack();
	openPlayerWindow();
}

rpl::producer<> BeyGramMusicService::lyricsUpdated() const {
	return _lyricsUpdated.events();
}

void BeyGramMusicService::refreshLyricsForCurrentTrack() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_currentLyrics = {};
		_lyricsUpdated.fire({});
		return;
	}
	if (track->source == TrackSource::YandexMusic
		&& _yandex.isAuthenticated()) {
		_yandex.fetchLyrics(
			track->id,
			[this, trackCopy = *track](YandexLyrics res, YandexApiError err) {
				if (err.ok() && !res.rawLrc.isEmpty()) {
					_currentLyrics = LyricsEngine::ParseLrc(
						res.rawLrc,
						res.source,
						trackCopy.durationMs);
					_lyricsUpdated.fire({});
					return;
				}
				_lyricsEngine.fetchFromLrcLib(
					trackCopy.artist,
					trackCopy.title,
					static_cast<int>(trackCopy.durationMs / 1000),
					[this](LyricsDocument doc, bool ok) {
						if (ok) {
							_currentLyrics = std::move(doc);
							_lyricsUpdated.fire({});
						}
					});
			});
	} else {
		_lyricsEngine.fetchFromLrcLib(
			track->artist,
			track->title,
			static_cast<int>(track->durationMs / 1000),
			[this](LyricsDocument doc, bool ok) {
				if (ok) {
					_currentLyrics = std::move(doc);
					_lyricsUpdated.fire({});
				}
			});
	}
}

void BeyGramMusicService::syncSmtc() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_smtc.clearMetadata();
		return;
	}
	_smtc.updateMetadata({
		track->title,
		track->artist,
		track->album,
		track->artworkUrl,
		_model.isPlaying(),
		track->durationMs,
		_model.positionMs(),
	});
}

} // namespace BeyGram::Music
