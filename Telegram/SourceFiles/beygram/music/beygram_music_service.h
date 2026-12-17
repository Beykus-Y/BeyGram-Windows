/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "beygram/music/beygram_audio_engine.h"
#include "beygram/music/beygram_lyrics_engine.h"
#include "beygram/music/beygram_music_model.h"
#include "beygram/music/beygram_smtc_bridge.h"
#include "beygram/music/yandex_music_client.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <rpl/event_stream.h>
#include <rpl/producer.h>

namespace BeyGram::Music {

class BeyGramMusicPlayerWidget;

// Application-scoped music service owning playback, queue, Yandex Music
// session, BG Kinetic lyrics, and Windows SMTC so playback persists when
// the Music Space window is closed.
class BeyGramMusicService final : public QObject {
public:
	static BeyGramMusicService &Instance();

	void initialize(const QString &tdataDir);
	void shutdown();

	void openPlayerWindow();

	void playCurrentTrack();
	void togglePlayPause();
	void next();
	void previous();
	void stop();
	void playProfileMusic(const ProfileMusicEntry &entry);

	[[nodiscard]] BeyGramMusicModel &model() { return _model; }
	[[nodiscard]] BeyGramAudioEngine &audio() { return _audio; }
	[[nodiscard]] YandexMusicClient &yandex() { return _yandex; }
	[[nodiscard]] LyricsEngine &lyricsEngine() { return _lyricsEngine; }
	[[nodiscard]] SmtcBridge &smtc() { return _smtc; }
	[[nodiscard]] const LyricsDocument &currentLyrics() const { return _currentLyrics; }
	[[nodiscard]] const QString &tdataDir() const { return _tdataDir; }

	[[nodiscard]] rpl::producer<> lyricsUpdated() const;
	void refreshLyricsForCurrentTrack();

private:
	BeyGramMusicService();
	~BeyGramMusicService() override = default;

	void syncSmtc();

	QString _tdataDir;
	bool _initialized = false;
	BeyGramMusicModel _model;
	BeyGramAudioEngine _audio;
	YandexMusicClient _yandex;
	LyricsEngine _lyricsEngine;
	SmtcBridge _smtc;
	LyricsDocument _currentLyrics;
	mutable rpl::event_stream<> _lyricsUpdated;
	QPointer<BeyGramMusicPlayerWidget> _window;

};

} // namespace BeyGram::Music
