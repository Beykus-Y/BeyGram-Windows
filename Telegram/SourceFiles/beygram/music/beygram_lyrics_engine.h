/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtNetwork/QNetworkAccessManager>

#include <functional>
#include <vector>

namespace BeyGram::Music {

struct LyricWord {
	QString text;
	qint64 startMs = 0;
	qint64 endMs = 0;
};

struct LyricLine {
	qint64 startMs = 0;
	qint64 endMs = 0;
	QString text;
	std::vector<LyricWord> words;
	bool hasWordTimings = false;
};

struct KineticPhrase {
	int sourceLineIndex = 0;
	qint64 startMs = 0;
	qint64 endMs = 0;
	std::vector<LyricWord> words;
};

struct LyricsDocument {
	QString source;
	bool synced = false;
	bool wordTimed = false;
	std::vector<LyricLine> lines;
	std::vector<KineticPhrase> kineticPhrases;
};

struct KineticSample {
	int activeLineIndex = -1;
	int activePhraseIndex = -1;
	int activeWordIndex = -1;
	double lineProgress = 0.0;
	double wordProgress = 0.0;
};

class LyricsEngine final : public QObject {
public:
	explicit LyricsEngine(QObject *parent = nullptr);

	// Parses standard LRC (`[mm:ss.xx]text`) and enhanced word-timed LRC
	// (`[mm:ss.xx]<mm:ss.xx>word ...`) into lines and BG Kinetic 1-5 word phrases.
	[[nodiscard]] static LyricsDocument ParseLrc(
		const QString &rawLrc,
		const QString &source = u"local"_q,
		qint64 trackDurationMs = 0);

	// Samples the active line, BG Kinetic phrase, and active word at positionMs.
	[[nodiscard]] static KineticSample SampleAt(
		const LyricsDocument &doc,
		qint64 positionMs);

	// Public LRCLIB fallback search by artist, title, and optional duration.
	void fetchFromLrcLib(
		const QString &artist,
		const QString &title,
		int durationSec,
		std::function<void(LyricsDocument, bool ok)> done);

private:
	QNetworkAccessManager _nam;

};

} // namespace BeyGram::Music
