/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "beygram/music/beygram_audio_engine.h"
#include "beygram/music/beygram_lyrics_engine.h"
#include "beygram/music/beygram_mini_player.h"
#include "beygram/music/beygram_music_model.h"
#include "beygram/music/beygram_smtc_bridge.h"
#include "beygram/music/yandex_music_client.h"
#include "ui/beygram/beygram_theme.h"

#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>
#include <QtWidgets/QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;
class QTabWidget;

namespace Ui::BeyGram {
class BeyGramGlBackdrop;
} // namespace Ui::BeyGram

namespace BeyGram::Music {

// Expandable BeyGram Music 2.0 Hub (compact mini-player + full desktop view
// with BG Wave visualizer, BG Kinetic synchronized lyrics, Queue/History,
// 10-band Equalizer, BG Mix controls, and Yandex Music browser).
class BeyGramMusicPlayerWidget final : public QWidget {
public:
	explicit BeyGramMusicPlayerWidget(
		const QString &tdataDir,
		QWidget *parent = nullptr);
	~BeyGramMusicPlayerWidget() override;

	void setExpanded(bool expanded);
	[[nodiscard]] bool isExpanded() const { return _expanded; }

	[[nodiscard]] BeyGramMusicModel &model() { return _model; }
	[[nodiscard]] YandexMusicClient &yandex() { return _yandex; }

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void setupUi();
	void playCurrentTrack();
	void refreshTrackUi();
	void refreshCoverAccent(const QString &artworkUrl);
	void refreshLyricsForCurrentTrack();
	void refreshQueueAndHistory();
	void startYandexDeviceLogin();
	void loadYandexMyWave();
	void loadYandexLikes();
	void runYandexSearch();

	QString _tdataDir;
	BeyGramMusicModel _model;
	BeyGramAudioEngine _audio;
	YandexMusicClient _yandex;
	LyricsEngine _lyricsEngine;
	SmtcBridge _smtc;
	LyricsDocument _currentLyrics;

	bool _expanded = true;
	double _wavePhase = 0.0;
	QTimer _animTimer;
	QNetworkAccessManager _coverNam;
	Ui::BeyGram::ColorTokens _activeColors;
	Ui::BeyGram::BeyGramGlBackdrop *_glBackdrop = nullptr;
	BeyGramMiniPlayer *_miniPlayer = nullptr;

	QLabel *_titleLabel = nullptr;
	QLabel *_artistLabel = nullptr;
	QLabel *_lyricsLabel = nullptr;
	QLabel *_yandexStatusLabel = nullptr;
	QPushButton *_playPauseBtn = nullptr;
	QPushButton *_expandBtn = nullptr;
	QPushButton *_fullscreenBtn = nullptr;
	QPushButton *_smartPreviewBtn = nullptr;
	QPushButton *_profileMusicBtn = nullptr;
	QPushButton *_shuffleBtn = nullptr;
	QPushButton *_repeatBtn = nullptr;
	QSlider *_seekSlider = nullptr;
	QSlider *_volumeSlider = nullptr;
	QTabWidget *_tabs = nullptr;
	QListWidget *_queueList = nullptr;
	QListWidget *_historyList = nullptr;
	QListWidget *_yandexResults = nullptr;
	QLineEdit *_searchInput = nullptr;

};

} // namespace BeyGram::Music
