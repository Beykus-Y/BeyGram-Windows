/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_mini_player.h"

#include "beygram/music/beygram_music_model.h"
#include "lang/lang_keys.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_glass.h"
#include "ui/beygram/beygram_theme.h"

#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

namespace BeyGram::Music {

BeyGramMiniPlayer::BeyGramMiniPlayer(
	QWidget *parent,
	BeyGramMusicModel *model)
: QWidget(parent)
, _model(model) {
	setFixedHeight(64);
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(12, 6, 12, 6);
	root->setSpacing(4);

	auto *row = new QHBoxLayout();
	row->setSpacing(8);
	auto *meta = new QVBoxLayout();
	meta->setSpacing(1);
	_titleLabel = new QLabel(tr::lng_beygram_music_idle(tr::now), this);
	_artistLabel = new QLabel(QString(), this);
	meta->addWidget(_titleLabel);
	meta->addWidget(_artistLabel);
	row->addLayout(meta, 1);

	_playBtn = new QPushButton(u">"_q, this);
	auto *nextBtn = new QPushButton(u">>"_q, this);
	auto *expandBtn = new QPushButton(tr::lng_beygram_music_expand(tr::now), this);

	QObject::connect(_playBtn, &QPushButton::clicked, this, [this] {
		if (_onTogglePlay) _onTogglePlay();
	});
	QObject::connect(nextBtn, &QPushButton::clicked, this, [this] {
		if (_onNext) _onNext();
	});
	QObject::connect(expandBtn, &QPushButton::clicked, this, [this] {
		if (_onExpand) _onExpand();
	});

	row->addWidget(_playBtn);
	row->addWidget(nextBtn);
	row->addWidget(expandBtn);
	root->addLayout(row);

	_progress = new QProgressBar(this);
	_progress->setRange(0, 1000);
	_progress->setValue(0);
	_progress->setTextVisible(false);
	_progress->setFixedHeight(3);
	root->addWidget(_progress);

	refresh();
}

void BeyGramMiniPlayer::setCallbacks(
		std::function<void()> onTogglePlay,
		std::function<void()> onNext,
		std::function<void()> onExpand) {
	_onTogglePlay = std::move(onTogglePlay);
	_onNext = std::move(onNext);
	_onExpand = std::move(onExpand);
}

void BeyGramMiniPlayer::refresh() {
	if (!_model) {
		return;
	}
	const auto *track = _model->currentTrack();
	if (!track) {
		_titleLabel->setText(tr::lng_beygram_music_idle(tr::now));
		_artistLabel->setText(QString());
		_playBtn->setText(u">"_q);
		_progress->setValue(0);
		return;
	}
	_titleLabel->setText(track->title);
	_artistLabel->setText(track->artist);
	_playBtn->setText(_model->isPlaying() ? u"||"_q : u">"_q);
	if (track->durationMs > 0) {
		_progress->setValue(static_cast<int>(
			std::clamp<qint64>(
				1000 * _model->positionMs() / track->durationMs,
				0,
				1000)));
	}
}

void BeyGramMiniPlayer::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	QPainter p(this);
	const auto colors = Ui::BeyGram::TokensFor(
		Ui::BeyGram::ThemePreset::Warm,
		Ui::BeyGram::ThemeMode::Dark,
		true);
	const auto design = Ui::BeyGram::ResolveDesignTokens(
		Ui::BeyGram::CurrentDesignProfile(),
		colors,
		true);
	Ui::BeyGram::PaintGlassSurface(
		p,
		rect().adjusted(4, 2, -4, -2),
		design.cardRadius,
		design,
		colors,
		true);
}

} // namespace BeyGram::Music
