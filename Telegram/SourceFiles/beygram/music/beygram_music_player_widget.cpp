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
, _activeColors(Ui::BeyGram::TokensFor(
	Ui::BeyGram::ThemePreset::Warm,
	Ui::BeyGram::ThemeMode::Dark,
	true)) {
	_glBackdrop = new Ui::BeyGram::BeyGramGlBackdrop(this);
	_glBackdrop->setColors(_activeColors, true);
	_glBackdrop->setMotionPreset(Ui::BeyGram::CurrentDesignProfile().motion);
	_glBackdrop->lower();

	auto &service = BeyGramMusicService::Instance();
	service.initialize(_tdataDir);

	setupUi();

	_animTimer.setInterval(33);
	QObject::connect(&_animTimer, &QTimer::timeout, this, [this] {
		auto &svc = BeyGramMusicService::Instance();
		auto &model = svc.model();
		auto &audio = svc.audio();
		if (model.isPlaying() || audio.isPlaying()) {
			_wavePhase += 0.12;
			if (audio.isPlaying()) {
				model.setPositionMs(audio.positionMs());
			} else {
				model.setPositionMs(model.positionMs() + 33);
			}
			const auto spectrum = audio.spectrum24();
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
			const auto dur = audio.durationMs();
			if (dur > 0 && _seekSlider && !_seekSlider->isSliderDown()) {
				_seekSlider->setValue(static_cast<int>(
					std::clamp<qint64>(1000 * model.positionMs() / dur, 0, 1000)));
			}
			const auto &lyrics = svc.currentLyrics();
			const auto sample = LyricsEngine::SampleAt(
				lyrics,
				model.positionMs());
			if (sample.activePhraseIndex >= 0
				&& sample.activePhraseIndex < static_cast<int>(
					lyrics.kineticPhrases.size())) {
				const auto &phrase = lyrics.kineticPhrases[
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
	// Playback continues in BeyGramMusicService after closing the window.
	BeyGramMusicService::Instance().model().saveState();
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
	const auto spectrum = BeyGramMusicService::Instance().audio().spectrum24();
	const auto playingNow = BeyGramMusicService::Instance().model().isPlaying();
	for (int i = 0; i < kWaveBarsCount; ++i) {
		const auto live = spectrum[static_cast<size_t>(i)];
		const auto amp = (BeyGramMusicService::Instance().audio().isPlaying() && live > 0.01f)
			? std::clamp(static_cast<double>(live), 0.12, 1.0)
			: (playingNow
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

	_miniPlayer = new BeyGramMiniPlayer(
		this,
		&BeyGramMusicService::Instance().model());
	_miniPlayer->setVisible(false);
	_miniPlayer->setCallbacks(
		[this] {
			BeyGramMusicService::Instance().togglePlayPause();
			refreshTrackUi();
		},
		[this] {
			BeyGramMusicService::Instance().next();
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
	_smartPreviewBtn->setChecked(
		BeyGramMusicService::Instance().model().smartPreviewEnabled());
	_profileMusicBtn = new QPushButton(tr::lng_beygram_music_set_profile(tr::now), this);
	_volumeSlider = new QSlider(Qt::Horizontal, this);
	_volumeSlider->setRange(0, 100);
	_volumeSlider->setValue(static_cast<int>(
		BeyGramMusicService::Instance().model().volume() * 100));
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
		BeyGramMusicService::Instance().model().setSmartPreviewEnabled(on);
	});
	QObject::connect(_profileMusicBtn, &QPushButton::clicked, this, [this] {
		auto &model = BeyGramMusicService::Instance().model();
		if (const auto *track = model.currentTrack()) {
			model.setProfileMusic({
				track->id,
				track->title,
				track->artist,
				track->source,
			});
		}
	});

	QObject::connect(prevBtn, &QPushButton::clicked, this, [this] {
		BeyGramMusicService::Instance().previous();
		refreshTrackUi();
		refreshLyricsForCurrentTrack();
	});
	QObject::connect(_playPauseBtn, &QPushButton::clicked, this, [this] {
		BeyGramMusicService::Instance().togglePlayPause();
		refreshTrackUi();
	});
	QObject::connect(nextBtn, &QPushButton::clicked, this, [this] {
		BeyGramMusicService::Instance().next();
		refreshTrackUi();
		refreshLyricsForCurrentTrack();
	});
	QObject::connect(_seekSlider, &QSlider::sliderReleased, this, [this] {
		auto &svc = BeyGramMusicService::Instance();
		const auto dur = svc.audio().durationMs();
		if (dur > 0) {
			const auto target = dur * _seekSlider->value() / 1000;
			svc.audio().seekMs(target);
			svc.model().setPositionMs(target);
		}
	});
	QObject::connect(_shuffleBtn, &QPushButton::clicked, this, [this] {
		auto &model = BeyGramMusicService::Instance().model();
		model.setShuffle(!model.shuffle());
	});
	QObject::connect(_repeatBtn, &QPushButton::clicked, this, [this] {
		auto &model = BeyGramMusicService::Instance().model();
		const auto nextMode = (model.repeat() == RepeatMode::Off)
			? RepeatMode::All
			: (model.repeat() == RepeatMode::All)
			? RepeatMode::One
			: RepeatMode::Off;
		model.setRepeat(nextMode);
	});
	QObject::connect(_volumeSlider, &QSlider::valueChanged, this, [this](int val) {
		auto &svc = BeyGramMusicService::Instance();
		svc.model().setVolume(val / 100.0);
		svc.audio().setVolume(val / 100.0);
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
	auto &yandex = BeyGramMusicService::Instance().yandex();
	if (!yandex.isConfigured()) {
		_yandexStatusLabel->setText(tr::lng_beygram_music_yandex_not_configured(tr::now));
	} else if (yandex.isAuthenticated()) {
		_yandexStatusLabel->setText(yandex.session().displayName);
	} else {
		_yandexStatusLabel->setText(tr::lng_beygram_music_yandex_signed_out(tr::now));
	}
	yLayout->addWidget(_yandexStatusLabel);

	auto *yActions = new QHBoxLayout();
	auto *loginBtn = new QPushButton(tr::lng_beygram_music_yandex_login(tr::now), yandexPage);
	auto *waveBtn = new QPushButton(tr::lng_beygram_music_yandex_wave(tr::now), yandexPage);
	auto *likesBtn = new QPushButton(tr::lng_beygram_music_yandex_likes(tr::now), yandexPage);
	loginBtn->setEnabled(yandex.isConfigured());
	waveBtn->setEnabled(yandex.isConfigured() && yandex.isAuthenticated());
	likesBtn->setEnabled(yandex.isConfigured() && yandex.isAuthenticated());
	yActions->addWidget(loginBtn);
	yActions->addWidget(waveBtn);
	yActions->addWidget(likesBtn);
	yLayout->addLayout(yActions);

	auto *searchRow = new QHBoxLayout();
	_searchInput = new QLineEdit(yandexPage);
	_searchInput->setPlaceholderText(tr::lng_beygram_music_search_placeholder(tr::now));
	auto *searchBtn = new QPushButton(tr::lng_beygram_music_search_btn(tr::now), yandexPage);
	searchBtn->setEnabled(yandex.isConfigured());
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
			auto &svc = BeyGramMusicService::Instance();
			svc.model().applyEqPreset(preset);
			svc.audio().setEqualizer(svc.model().equalizer());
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
		slider->setValue(static_cast<int>(
			BeyGramMusicService::Instance().model().equalizer().bandsDb[i]));
		QObject::connect(slider, &QSlider::valueChanged, this, [this, i](int db) {
			auto &svc = BeyGramMusicService::Instance();
			auto eq = svc.model().equalizer();
			eq.enabled = true;
			eq.preset = EqPreset::Custom;
			eq.bandsDb[i] = db;
			svc.model().setEqualizer(eq);
			svc.audio().setEqualizer(eq);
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
	BeyGramMusicService::Instance().playCurrentTrack();
}

void BeyGramMusicPlayerWidget::refreshTrackUi() {
	const auto &model = BeyGramMusicService::Instance().model();
	const auto *track = model.currentTrack();
	if (!track) {
		_titleLabel->setText(tr::lng_beygram_music_idle(tr::now));
		_artistLabel->setText(QString());
		_playPauseBtn->setText(u">"_q);
		return;
	}
	_titleLabel->setText(track->title);
	_artistLabel->setText(track->artist);
	_playPauseBtn->setText(model.isPlaying() ? u"||"_q : u">"_q);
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
	BeyGramMusicService::Instance().refreshLyricsForCurrentTrack();
}

void BeyGramMusicPlayerWidget::refreshQueueAndHistory() {
	if (!_queueList || !_historyList) {
		return;
	}
	const auto &model = BeyGramMusicService::Instance().model();
	_queueList->clear();
	for (const auto &t : model.queue()) {
		_queueList->addItem(u"%1 — %2"_q.arg(t.artist, t.title));
	}
	_historyList->clear();
	for (const auto &t : model.history()) {
		_historyList->addItem(u"%1 — %2"_q.arg(t.artist, t.title));
	}
}

void BeyGramMusicPlayerWidget::startYandexDeviceLogin() {
	auto &yandex = BeyGramMusicService::Instance().yandex();
	yandex.requestDeviceCode([this](YandexDeviceCode code, YandexApiError err) {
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
				auto &y = BeyGramMusicService::Instance().yandex();
				y.pollDeviceToken(
					dc,
					[this](YandexAuthSession session, YandexApiError pErr) {
						if (pErr.ok()) {
							BeyGramMusicService::Instance().yandex().saveSession(
								_tdataDir);
							_yandexStatusLabel->setText(session.displayName);
						} else {
							_yandexStatusLabel->setText(pErr.message);
						}
					});
			});
	});
}

void BeyGramMusicPlayerWidget::loadYandexMyWave() {
	BeyGramMusicService::Instance().yandex().fetchMyWave(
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
			BeyGramMusicService::Instance().model().setQueue(std::move(items), 0);
			playCurrentTrack();
			refreshTrackUi();
			refreshQueueAndHistory();
			refreshLyricsForCurrentTrack();
		});
}

void BeyGramMusicPlayerWidget::loadYandexLikes() {
	BeyGramMusicService::Instance().yandex().fetchLikedTracks(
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
			BeyGramMusicService::Instance().model().setQueue(std::move(items), 0);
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
	BeyGramMusicService::Instance().yandex().search(
		q,
		[this](YandexSearchResult res, YandexApiError err) {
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
