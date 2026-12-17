/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtWidgets/QWidget>
#include <rpl/lifetime.h>

#include <functional>

class QLabel;
class QProgressBar;
class QPushButton;

namespace BeyGram::Music {

class BeyGramMusicModel;

// Compact glass-styled persistent mini-player bar that mirrors the active
// BeyGramMusicModel state and expands to the full Music Space on click.
class BeyGramMiniPlayer final : public QWidget {
public:
	explicit BeyGramMiniPlayer(
		QWidget *parent,
		BeyGramMusicModel *model = nullptr);

	void setCallbacks(
		std::function<void()> onTogglePlay,
		std::function<void()> onNext,
		std::function<void()> onExpand);
	void refresh();

	[[nodiscard]] rpl::lifetime &lifetime() { return _lifetime; }

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	BeyGramMusicModel *_model = nullptr;
	QLabel *_titleLabel = nullptr;
	QLabel *_artistLabel = nullptr;
	QProgressBar *_progress = nullptr;
	QPushButton *_playBtn = nullptr;
	std::function<void()> _onTogglePlay;
	std::function<void()> _onNext;
	std::function<void()> _onExpand;
	rpl::lifetime _lifetime;

};

} // namespace BeyGram::Music
