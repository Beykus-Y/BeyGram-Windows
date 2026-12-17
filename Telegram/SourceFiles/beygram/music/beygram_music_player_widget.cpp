/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_music_player_widget.h"

#include "lang/lang_keys.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_gl_backdrop.h"
#include "ui/beygram/beygram_glass.h"
#include "ui/beygram/beygram_theme.h"

#include <QtCore/QDesktopServices>
#include <QtCore/QUrl>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QResizeEvent>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>

#include <cmath>

namespace BeyGram::Music {
namespace {

constexpr auto kWaveBarsCount = 24;

} // namespace

BeyGramMusicPlayerWidget::BeyGramMusicPlayerWidget(
	const QString &tdataDir,
	QWidget *parent)
: QWidget(parent)
, _tdataDir(tdataDir)
, _model(this)
, _audio(this)
, _yandex(this)
, _lyricsEngine(this)
, _smtc(this)
, _activeColors(Ui::BeyGram::TokensFor(
	Ui::BeyGram::ThemePreset::Warm,
	Ui::BeyGram::ThemeMode::Dark,
	true)) {
	_glBackdrop = new Ui::BeyGram::BeyGramGlBackdrop(this);
	_glBackdrop->setColors(_activeColors, true);
	_glBackdrop->setMotionPreset(Ui::BeyGram::CurrentDesignProfile().motion);
	_glBackdrop->lower();

	_model.setStorageDir(_tdataDir);
	_model.loadState();
	_audio.setCacheDir(_tdataDir + u"/beygram_music_cache"_q);
	_audio.setVolume(_model.volume());
	_audio.setEqualizer(_model.equalizer());
	_audio.setBgMix(_model.bgMix());
	_audio.setOnTrackFinished([this] {
		_model.next();
		playCurrentTrack();
		refreshTrackUi();
		refreshLyricsForCurrentTrack();
	});
	_yandex.loadSession(_tdataDir);

	setupUi();
	_smtc.setCallbacks(
		[this] {
			if (_audio.isPlaying()) {
				_audio.pause();
				_model.setPlaying(false);
			} else {
				_audio.resume();
				_model.setPlaying(true);
			}
			refreshTrackUi();
		},
		[this] {
			_model.next();
			playCurrentTrack();
			refreshTrackUi();
			refreshLyricsForCurrentTrack();
		},
		[this] {
			_model.previous();
			playCurrentTrack();
			refreshTrackUi();
			refreshLyricsForCurrentTrack();
		},
		[this] {
			_audio.stop();
			_model.setPlaying(false);
			_model.setPositionMs(0);
			refreshTrackUi();
		});
	_smtc.installGlobalMediaKeys();
	_smtc.attachWindow(this);

	_animTimer.setInterval(33);
	QObject::connect(&_animTimer, &QTimer::timeout, this, [this] {
		if (_model.isPlaying() || _audio.isPlaying()) {
			_wavePhase += 0.12;
			if (_audio.isPlaying()) {
				_model.setPositionMs(_audio.positionMs());
			} else {
				_model.setPositionMs(_model.positionMs() + 33);
			}
			const auto spectrum = _audio.spectrum24();
			float energySum = 0.0f;
			for (const auto v : spectrum) {
				energySum += v;
			}
			if (_glBackdrop) {
				_glBackdrop->setAudioEnergy(energySum / 24.0f);
			}
			if (_miniPlayer) {
				_miniPlayer->refresh();
			}
			const auto dur = _audio.durationMs();
			if (dur > 0 && _seekSlider && !_seekSlider->isSliderDown()) {
				_seekSlider->setValue(static_cast<int>(
					std::clamp<qint64>(1000 * _model.positionMs() / dur, 0, 1000)));
			}
			const auto sample = LyricsEngine::SampleAt(
				_currentLyrics,
				_model.positionMs());
			if (sample.activePhraseIndex >= 0
				&& sample.activePhraseIndex < static_cast<int>(
					_currentLyrics.kineticPhrases.size())) {
				const auto &phrase = _currentLyrics.kineticPhrases[
					sample.activePhraseIndex];
				QStringList words;
				for (int i = 0; i < static_cast<int>(phrase.words.size()); ++i) {
					const auto w = phrase.words[i].text.toHtmlEscaped();
					if (i == sample.activeWordIndex) {
						words.push_back(u"<b>%1</b>"_q.arg(w));
					} else {
						words.push_back(w);
					}
				}
				_lyricsLabel->setText(words.join(QLatin1Char(' ')));
			}
			update();
		}
	});
	_animTimer.start();

	refreshTrackUi();
	refreshQueueAndHistory();
}

BeyGramMusicPlayerWidget::~BeyGramMusicPlayerWidget() {
	_model.saveState();
}

void BeyGramMusicPlayerWidget::setExpanded(bool expanded) {
	_expanded = expanded;
	if (_tabs) {
		_tabs->setVisible(_expanded);
	}
	if (_lyricsLabel) {
		_lyricsLabel->setVisible(_expanded);
	}
	if (_miniPlayer) {
		_miniPlayer->setVisible(!_expanded);
		_miniPlayer->refresh();
	}
	updateGeometry();
	update();
}

void BeyGramMusicPlayerWidget::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	if (_glBackdrop) {
		_glBackdrop->setGeometry(rect());
	}
}

void BeyGramMusicPlayerWidget::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	QPainter p(this);
	const auto &colors = _activeColors;
	const auto design = Ui::BeyGram::ResolveDesignTokens(
		Ui::BeyGram::CurrentDesignProfile(),
		colors,
		true);

	Ui::BeyGram::PaintGlassSurface(
		p,
		rect().adjusted(6, 6, -6, -6),
		design.cardRadius,
		design,
		colors,
		true);

	// BG Wave visualizer strip at the bottom of the header area.
	const auto waveTop = 18;
	const auto waveHeight = 28;
	const auto startX = 18;
	const auto barWidth = 4;
	const auto gap = 3;
	p.save();
	p.setPen(Qt::NoPen);
	auto barColor = colors.accent;
	barColor.setAlpha(190);
	p.setBrush(barColor);
	const auto spectrum = _audio.spectrum24();
	for (int i = 0; i < kWaveBarsCount; ++i) {
		const auto live = spectrum[static_cast<size_t>(i)];
		const auto amp = (_audio.isPlaying() && live > 0.01f)
			? std::clamp(static_cast<double>(live), 0.12, 1.0)
			: (_model.isPlaying()
				? (0.25 + 0.65 * std::abs(std::sin(_wavePhase + i * 0.45)))
				: 0.15);
		const auto h = static_cast<int>(waveHeight * amp);
		const auto x = startX + i * (barWidth + gap);
		const auto y = waveTop + (waveHeight - h);
		p.drawRoundedRect(QRect(x, y, barWidth, h), 2, 2);
	}
	p.restore();
}

void BeyGramMusicPlayerWidget::setupUi() {
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(16, 52, 16, 16);
	root->setSpacing(10);

	auto *header = new QHBoxLayout();
	auto *metaCol = new QVBoxLayout();
	_titleLabel = new QLabel(tr::lng_beygram_music_idle(tr::now), this);
	_artistLabel = new QLabel(QString(), this);
	metaCol->addWidget(_titleLabel);
	metaCol->addWidget(_artistLabel);
	header->addLayout(metaCol, 1);

	_expandBtn = new QPushButton(tr::lng_beygram_music_toggle_view(tr::now), this);
	QObject::connect(_expandBtn, &QPushButton::clicked, this, [this] {
		setExpanded(!_expanded);
	});
	header->addWidget(_expandBtn);

	_fullscreenBtn = new QPushButton(tr::lng_beygram_music_fullscreen(tr::now), this);
	QObject::connect(_fullscreenBtn, &QPushButton::clicked, this, [this] {
		if (isFullScreen()) {
			showNormal();
		} else {
			showFullScreen();
		}
	});
	header->addWidget(_fullscreenBtn);
	root->addLayout(header);

	_miniPlayer = new BeyGramMiniPlayer(&_model, this);
	_miniPlayer->setVisible(false);
	_miniPlayer->setCallbacks(
		[this] {
			if (_model.isPlaying()) {
				_audio.pause();
				_model.setPlaying(false);
			} else {
				_audio.resume();
				_model.setPlaying(true);
			}
			refreshTrackUi();
		},
		[this] {
			_model.next();
			playCurrentTrack();
			refreshTrackUi();
			refreshLyricsForCurrentTrack();
		},
		[this] { setExpanded(true); });
	root->addWidget(_miniPlayer);

	_lyricsLabel = new QLabel(tr::lng_beygram_music_no_lyrics(tr::now), this);
	_lyricsLabel->setWordWrap(true);
	_lyricsLabel->setTextFormat(Qt::RichText);
	root->addWidget(_lyricsLabel);

	_seekSlider = new QSlider(Qt::Horizontal, this);
	_seekSlider->setRange(0, 1000);
	root->addWidget(_seekSlider);

	auto *controls = new QHBoxLayout();
	auto *prevBtn = new QPushButton(u"<<"_q, this);
	_playPauseBtn = new QPushButton(u">"_q, this);
	auto *nextBtn = new QPushButton(u">>"_q, this);
	_shuffleBtn = new QPushButton(tr::lng_beygram_music_shuffle(tr::now), this);
	_repeatBtn = new QPushButton(tr::lng_beygram_music_repeat(tr::now), this);
	_smartPreviewBtn = new QPushButton(tr::lng_beygram_music_smart_preview(tr::now), this);
	_smartPreviewBtn->setCheckable(true);
	_smartPreviewBtn->setChecked(_model.smartPreviewEnabled());
	_profileMusicBtn = new QPushButton(tr::lng_beygram_music_set_profile(tr::now), this);
	_volumeSlider = new QSlider(Qt::Horizontal, this);
	_volumeSlider->setRange(0, 100);
	_volumeSlider->setValue(static_cast<int>(_model.volume() * 100));
	_volumeSlider->setMaximumWidth(110);

	controls->addWidget(prevBtn);
	controls->addWidget(_playPauseBtn);
	controls->addWidget(nextBtn);
	controls->addWidget(_shuffleBtn);
	controls->addWidget(_repeatBtn);
	controls->addWidget(_smartPreviewBtn);
	controls->addWidget(_profileMusicBtn);
	controls->addStretch(1);
	controls->addWidget(_volumeSlider);
	root->addLayout(controls);

	QObject::connect(_smartPreviewBtn, &QPushButton::toggled, this, [this](bool on) {
		_model.setSmartPreviewEnabled(on);
	});
	QObject::connect(_profileMusicBtn, &QPushButton::clicked, this, [this] {
		if (const auto *track = _model.currentTrack()) {
			_model.setProfileMusic({
				track->id,
				track->title,
				track->artist,
				track->source,
			});
		}
	});

	QObject::connect(prevBtn, &QPushButton::clicked, this, [this] {
		_model.previous();
		playCurrentTrack();
		refreshTrackUi();
		refreshLyricsForCurrentTrack();
	});
	QObject::connect(_playPauseBtn, &QPushButton::clicked, this, [this] {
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
		refreshTrackUi();
	});
	QObject::connect(nextBtn, &QPushButton::clicked, this, [this] {
		_model.next();
		playCurrentTrack();
		refreshTrackUi();
		refreshLyricsForCurrentTrack();
	});
	QObject::connect(_seekSlider, &QSlider::sliderReleased, this, [this] {
		const auto dur = _audio.durationMs();
		if (dur > 0) {
			const auto target = dur * _seekSlider->value() / 1000;
			_audio.seekMs(target);
			_model.setPositionMs(target);
		}
	});
	QObject::connect(_shuffleBtn, &QPushButton::clicked, this, [this] {
		_model.setShuffle(!_model.shuffle());
	});
	QObject::connect(_repeatBtn, &QPushButton::clicked, this, [this] {
		const auto nextMode = (_model.repeat() == RepeatMode::Off)
			? RepeatMode::All
			: (_model.repeat() == RepeatMode::All)
			? RepeatMode::One
			: RepeatMode::Off;
		_model.setRepeat(nextMode);
	});
	QObject::connect(_volumeSlider, &QSlider::valueChanged, this, [this](int val) {
		_model.setVolume(val / 100.0);
		_audio.setVolume(val / 100.0);
	});

	_tabs = new QTabWidget(this);

	// Queue & History tab
	auto *queuePage = new QWidget(this);
	auto *qLayout = new QHBoxLayout(queuePage);
	_queueList = new QListWidget(queuePage);
	_historyList = new QListWidget(queuePage);
	qLayout->addWidget(_queueList);
	qLayout->addWidget(_historyList);
	_tabs->addTab(queuePage, tr::lng_beygram_music_tab_queue(tr::now));

	// Yandex Music tab
	auto *yandexPage = new QWidget(this);
	auto *yLayout = new QVBoxLayout(yandexPage);
	_yandexStatusLabel = new QLabel(yandexPage);
	if (!_yandex.isConfigured()) {
		_yandexStatusLabel->setText(tr::lng_beygram_music_yandex_not_configured(tr::now));
	} else if (_yandex.isAuthenticated()) {
		_yandexStatusLabel->setText(_yandex.session().displayName);
	} else {
		_yandexStatusLabel->setText(tr::lng_beygram_music_yandex_signed_out(tr::now));
	}
	yLayout->addWidget(_yandexStatusLabel);

	auto *yActions = new QHBoxLayout();
	auto *loginBtn = new QPushButton(tr::lng_beygram_music_yandex_login(tr::now), yandexPage);
	auto *waveBtn = new QPushButton(tr::lng_beygram_music_yandex_wave(tr::now), yandexPage);
	auto *likesBtn = new QPushButton(tr::lng_beygram_music_yandex_likes(tr::now), yandexPage);
	loginBtn->setEnabled(_yandex.isConfigured());
	waveBtn->setEnabled(_yandex.isConfigured() && _yandex.isAuthenticated());
	likesBtn->setEnabled(_yandex.isConfigured() && _yandex.isAuthenticated());
	yActions->addWidget(loginBtn);
	yActions->addWidget(waveBtn);
	yActions->addWidget(likesBtn);
	yLayout->addLayout(yActions);

	auto *searchRow = new QHBoxLayout();
	_searchInput = new QLineEdit(yandexPage);
	_searchInput->setPlaceholderText(tr::lng_beygram_music_search_placeholder(tr::now));
	auto *searchBtn = new QPushButton(tr::lng_beygram_music_search_btn(tr::now), yandexPage);
	searchBtn->setEnabled(_yandex.isConfigured());
	searchRow->addWidget(_searchInput, 1);
	searchRow->addWidget(searchBtn);
	yLayout->addLayout(searchRow);

	_yandexResults = new QListWidget(yandexPage);
	yLayout->addWidget(_yandexResults, 1);
	_tabs->addTab(yandexPage, tr::lng_beygram_music_tab_yandex(tr::now));

	QObject::connect(loginBtn, &QPushButton::clicked, this, [this] {
		startYandexDeviceLogin();
	});
	QObject::connect(waveBtn, &QPushButton::clicked, this, [this] {
		loadYandexMyWave();
	});
	QObject::connect(likesBtn, &QPushButton::clicked, this, [this] {
		loadYandexLikes();
	});
	QObject::connect(searchBtn, &QPushButton::clicked, this, [this] {
		runYandexSearch();
	});

	// Equalizer & BG Mix tab
	auto *eqPage = new QWidget(this);
	auto *eqLayout = new QVBoxLayout(eqPage);
	auto *eqPresets = new QHBoxLayout();
	const auto addPreset = [&](const QString &name, EqPreset preset) {
		auto *btn = new QPushButton(name, eqPage);
		QObject::connect(btn, &QPushButton::clicked, this, [this, preset] {
			_model.applyEqPreset(preset);
			_audio.setEqualizer(_model.equalizer());
		});
		eqPresets->addWidget(btn);
	};
	addPreset(u"Flat"_q, EqPreset::Flat);
	addPreset(u"Bass"_q, EqPreset::BassBoost);
	addPreset(u"Vocal"_q, EqPreset::Vocal);
	addPreset(u"Electronic"_q, EqPreset::Electronic);
	eqLayout->addLayout(eqPresets);

	auto *bandsRow = new QHBoxLayout();
	const char *labels[] = {
		"32", "64", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"
	};
	for (int i = 0; i < 10; ++i) {
		auto *col = new QVBoxLayout();
		auto *slider = new QSlider(Qt::Vertical, eqPage);
		slider->setRange(-12, 12);
		slider->setValue(static_cast<int>(_model.equalizer().bandsDb[i]));
		QObject::connect(slider, &QSlider::valueChanged, this, [this, i](int db) {
			auto eq = _model.equalizer();
			eq.enabled = true;
			eq.preset = EqPreset::Custom;
			eq.bandsDb[i] = db;
			_model.setEqualizer(eq);
			_audio.setEqualizer(eq);
		});
		col->addWidget(slider, 1);
		col->addWidget(new QLabel(QString::fromLatin1(labels[i]), eqPage));
		bandsRow->addLayout(col);
	}
	eqLayout->addLayout(bandsRow, 1);
	_tabs->addTab(eqPage, tr::lng_beygram_music_tab_eq(tr::now));

	root->addWidget(_tabs, 1);
}

void BeyGramMusicPlayerWidget::playCurrentTrack() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_audio.stop();
		return;
	}
	if (track->source == TrackSource::YandexMusic
		&& track->streamOrPath.isEmpty()
		&& _yandex.isAuthenticated()) {
		const auto id = track->id;
		const auto preview = _model.smartPreviewEnabled();
		_yandex.resolveStreamUrl(
			id,
			[this, id, preview](QString url, YandexApiError err) {
				if (err.ok() && !url.isEmpty()) {
					_audio.playSource(id, url, preview);
				} else if (!err.message.isEmpty() && _yandexStatusLabel) {
					_yandexStatusLabel->setText(err.message);
				}
			});
	} else if (!track->streamOrPath.isEmpty()) {
		_audio.playSource(
			track->id,
			track->streamOrPath,
			_model.smartPreviewEnabled());
	}
}

void BeyGramMusicPlayerWidget::refreshTrackUi() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_titleLabel->setText(tr::lng_beygram_music_idle(tr::now));
		_artistLabel->setText(QString());
		_playPauseBtn->setText(u">"_q);
		_smtc.clearMetadata();
		return;
	}
	_titleLabel->setText(track->title);
	_artistLabel->setText(track->artist);
	_playPauseBtn->setText(_model.isPlaying() ? u"||"_q : u">"_q);
	_smtc.updateMetadata({
		track->title,
		track->artist,
		track->album,
		track->artworkUrl,
		_model.isPlaying(),
		track->durationMs,
		_model.positionMs(),
	});
	refreshCoverAccent(track->artworkUrl);
	if (_miniPlayer) {
		_miniPlayer->refresh();
	}
}

void BeyGramMusicPlayerWidget::refreshCoverAccent(const QString &artworkUrl) {
	if (artworkUrl.isEmpty() || !artworkUrl.startsWith(u"http"_q)) {
		return;
	}
	auto *reply = _coverNam.get(QNetworkRequest(QUrl(artworkUrl)));
	QObject::connect(reply, &QNetworkReply::finished, this, [this, reply] {
		const auto data = reply->readAll();
		const auto ok = (reply->error() == QNetworkReply::NoError);
		reply->deleteLater();
		if (!ok || data.isEmpty()) {
			return;
		}
		QImage img;
		if (!img.loadFromData(data)) {
			return;
		}
		const auto accent = Ui::BeyGram::ExtractVibrantAccent(img);
		if (accent.isValid()) {
			_activeColors = Ui::BeyGram::TokensFor(
				Ui::BeyGram::ThemePreset::Warm,
				Ui::BeyGram::ThemeMode::Dark,
				true,
				accent);
			if (_glBackdrop) {
				_glBackdrop->setColors(_activeColors, true);
			}
			update();
		}
	});
}

void BeyGramMusicPlayerWidget::refreshLyricsForCurrentTrack() {
	const auto *track = _model.currentTrack();
	if (!track) {
		_currentLyrics = {};
		_lyricsLabel->setText(tr::lng_beygram_music_no_lyrics(tr::now));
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
					return;
				}
				_lyricsEngine.fetchFromLrcLib(
					trackCopy.artist,
					trackCopy.title,
					static_cast<int>(trackCopy.durationMs / 1000),
					[this](LyricsDocument doc, bool ok) {
						if (ok) {
							_currentLyrics = std::move(doc);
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
				}
			});
	}
}

void BeyGramMusicPlayerWidget::refreshQueueAndHistory() {
	if (!_queueList || !_historyList) {
		return;
	}
	_queueList->clear();
	for (const auto &t : _model.queue()) {
		_queueList->addItem(u"%1 — %2"_q.arg(t.artist, t.title));
	}
	_historyList->clear();
	for (const auto &t : _model.history()) {
		_historyList->addItem(u"%1 — %2"_q.arg(t.artist, t.title));
	}
}

void BeyGramMusicPlayerWidget::startYandexDeviceLogin() {
	_yandex.requestDeviceCode([this](YandexDeviceCode code, YandexApiError err) {
		if (!err.ok()) {
			_yandexStatusLabel->setText(err.message);
			return;
		}
		_yandexStatusLabel->setText(
			u"%1 (%2)"_q.arg(code.userCode, code.verificationUrl));
		QDesktopServices::openUrl(QUrl(code.verificationUrl));
		QTimer::singleShot(
			std::max(3, code.intervalSeconds) * 1000,
			this,
			[this, dc = code.deviceCode] {
				_yandex.pollDeviceToken(
					dc,
					[this](YandexAuthSession session, YandexApiError pErr) {
						if (pErr.ok()) {
							_yandex.saveSession(_tdataDir);
							_yandexStatusLabel->setText(session.displayName);
						} else {
							_yandexStatusLabel->setText(pErr.message);
						}
					});
			});
	});
}

void BeyGramMusicPlayerWidget::loadYandexMyWave() {
	_yandex.fetchMyWave(
		QString(),
		[this](YandexWaveBatch batch, YandexApiError err) {
			if (!err.ok()) {
				_yandexStatusLabel->setText(err.message);
				return;
			}
			std::vector<MusicTrackItem> items;
			_yandexResults->clear();
			for (const auto &t : batch.tracks) {
				items.push_back({
					t.id,
					TrackSource::YandexMusic,
					t.title,
					t.artistsDisplay(),
					t.album.title,
					t.coverUrl(),
					QString(),
					t.durationMs,
					t.liked,
					false,
				});
				_yandexResults->addItem(
					u"%1 — %2"_q.arg(t.artistsDisplay(), t.title));
			}
			_model.setQueue(std::move(items), 0);
			playCurrentTrack();
			refreshTrackUi();
			refreshQueueAndHistory();
			refreshLyricsForCurrentTrack();
		});
}

void BeyGramMusicPlayerWidget::loadYandexLikes() {
	_yandex.fetchLikedTracks(
		[this](std::vector<YandexTrack> tracks, YandexApiError err) {
			if (!err.ok()) {
				_yandexStatusLabel->setText(err.message);
				return;
			}
			std::vector<MusicTrackItem> items;
			_yandexResults->clear();
			for (const auto &t : tracks) {
				items.push_back({
					t.id,
					TrackSource::YandexMusic,
					t.title,
					t.artistsDisplay(),
					t.album.title,
					t.coverUrl(),
					QString(),
					t.durationMs,
					true,
					false,
				});
				_yandexResults->addItem(
					u"%1 — %2"_q.arg(t.artistsDisplay(), t.title));
			}
			_model.setQueue(std::move(items), 0);
			playCurrentTrack();
			refreshTrackUi();
			refreshQueueAndHistory();
		});
}

void BeyGramMusicPlayerWidget::runYandexSearch() {
	const auto q = _searchInput->text().trimmed();
	if (q.isEmpty()) {
		return;
	}
	_yandex.search(q, [this](YandexSearchResult res, YandexApiError err) {
		if (!err.ok()) {
			_yandexStatusLabel->setText(err.message);
			return;
		}
		_yandexResults->clear();
		for (const auto &t : res.tracks) {
			_yandexResults->addItem(
				u"%1 — %2"_q.arg(t.artistsDisplay(), t.title));
		}
	});
}

} // namespace BeyGram::Music
