/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/beygram_lyrics_engine.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>

namespace BeyGram::Music {
namespace {

constexpr auto kMaxWordsPerKineticPhrase = 5;

[[nodiscard]] qint64 ParseTimestampMs(
		const QString &minStr,
		const QString &secStr,
		const QString &fracStr) {
	const auto mins = minStr.toLongLong();
	const auto secs = secStr.toLongLong();
	auto ms = fracStr.toLongLong();
	if (fracStr.size() == 1) {
		ms *= 100;
	} else if (fracStr.size() == 2) {
		ms *= 10;
	}
	return (mins * 60 + secs) * 1000 + ms;
}

void BuildKineticPhrases(LyricsDocument &doc) {
	doc.kineticPhrases.clear();
	for (int lineIdx = 0; lineIdx < static_cast<int>(doc.lines.size()); ++lineIdx) {
		auto &line = doc.lines[lineIdx];
		if (line.text.trimmed().isEmpty()) {
			continue;
		}
		// Synthesize approximate word timings when only line timestamps exist.
		if (!line.hasWordTimings || line.words.empty()) {
			const auto tokens = line.text.split(
				QRegularExpression(u"\\s+"_q),
				Qt::SkipEmptyParts);
			const auto count = std::max(1, static_cast<int>(tokens.size()));
			const auto span = std::max<qint64>(250, line.endMs - line.startMs);
			const auto step = span / count;
			line.words.clear();
			for (int i = 0; i < tokens.size(); ++i) {
				const auto s = line.startMs + i * step;
				const auto e = (i + 1 == tokens.size())
					? line.endMs
					: (s + step);
				line.words.push_back({ tokens[i], s, std::max(s + 40, e) });
			}
		}

		// Group into 1-5 word BG Kinetic visual phrases.
		for (int i = 0; i < static_cast<int>(line.words.size()); i += kMaxWordsPerKineticPhrase) {
			const auto end = std::min(
				static_cast<int>(line.words.size()),
				i + kMaxWordsPerKineticPhrase);
			KineticPhrase phrase;
			phrase.sourceLineIndex = lineIdx;
			phrase.startMs = line.words[i].startMs;
			phrase.endMs = line.words[end - 1].endMs;
			for (int j = i; j < end; ++j) {
				phrase.words.push_back(line.words[j]);
			}
			doc.kineticPhrases.push_back(std::move(phrase));
		}
	}
}

} // namespace

LyricsEngine::LyricsEngine(QObject *parent)
: QObject(parent) {
}

LyricsDocument LyricsEngine::ParseLrc(
		const QString &rawLrc,
		const QString &source,
		qint64 trackDurationMs) {
	LyricsDocument doc;
	doc.source = source;

	static const QRegularExpression lineRe(
		u"^\\[(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?\\](.*)$"_q);
	static const QRegularExpression wordRe(
		u"<(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?>([^<]*)"_q);

	const auto rawLines = rawLrc.split(QLatin1Char('\n'));
	for (const auto &rawLine : rawLines) {
		const auto trimmed = rawLine.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const auto match = lineRe.match(trimmed);
		if (!match.hasMatch()) {
			continue;
		}
		LyricLine line;
		line.startMs = ParseTimestampMs(
			match.captured(1),
			match.captured(2),
			match.captured(3));
		auto body = match.captured(4).trimmed();

		auto it = wordRe.globalMatch(body);
		if (it.hasNext()) {
			line.hasWordTimings = true;
			doc.wordTimed = true;
			QStringList plainWords;
			while (it.hasNext()) {
				const auto wm = it.next();
				const auto wStart = ParseTimestampMs(
					wm.captured(1),
					wm.captured(2),
					wm.captured(3));
				const auto wText = wm.captured(4).trimmed();
				if (!wText.isEmpty()) {
					if (!line.words.empty()) {
						line.words.back().endMs = std::max(
							line.words.back().startMs + 40,
							wStart);
					}
					line.words.push_back({ wText, wStart, wStart + 350 });
					plainWords.push_back(wText);
				}
			}
			line.text = plainWords.join(QLatin1Char(' '));
		} else {
			line.text = body;
		}
		doc.lines.push_back(std::move(line));
	}

	if (!doc.lines.empty()) {
		doc.synced = true;
		std::stable_sort(
			doc.lines.begin(),
			doc.lines.end(),
			[](const LyricLine &a, const LyricLine &b) {
				return a.startMs < b.startMs;
			});
		for (size_t i = 0; i < doc.lines.size(); ++i) {
			const auto nextStart = (i + 1 < doc.lines.size())
				? doc.lines[i + 1].startMs
				: (trackDurationMs > doc.lines[i].startMs
					? trackDurationMs
					: doc.lines[i].startMs + 4000);
			doc.lines[i].endMs = std::max(doc.lines[i].startMs + 250, nextStart);
			if (doc.lines[i].hasWordTimings && !doc.lines[i].words.empty()) {
				doc.lines[i].words.back().endMs = std::max(
					doc.lines[i].words.back().startMs + 80,
					doc.lines[i].endMs);
			}
		}
	} else if (!rawLrc.trimmed().isEmpty()) {
		// Unsynced plain lyrics fallback.
		qint64 cursor = 0;
		for (const auto &plain : rawLines) {
			const auto t = plain.trimmed();
			if (t.isEmpty()) {
				continue;
			}
			doc.lines.push_back({ cursor, cursor + 3500, t, {}, false });
			cursor += 3500;
		}
	}

	BuildKineticPhrases(doc);
	return doc;
}

KineticSample LyricsEngine::SampleAt(
		const LyricsDocument &doc,
		qint64 positionMs) {
	KineticSample sample;
	for (int i = 0; i < static_cast<int>(doc.lines.size()); ++i) {
		const auto &line = doc.lines[i];
		if (positionMs >= line.startMs && positionMs < line.endMs) {
			sample.activeLineIndex = i;
			const auto span = std::max<qint64>(1, line.endMs - line.startMs);
			sample.lineProgress = std::clamp(
				static_cast<double>(positionMs - line.startMs) / span,
				0.0,
				1.0);
			break;
		}
	}
	for (int i = 0; i < static_cast<int>(doc.kineticPhrases.size()); ++i) {
		const auto &phrase = doc.kineticPhrases[i];
		if (positionMs >= phrase.startMs && positionMs < phrase.endMs) {
			sample.activePhraseIndex = i;
			for (int w = 0; w < static_cast<int>(phrase.words.size()); ++w) {
				const auto &word = phrase.words[w];
				if (positionMs >= word.startMs && positionMs < word.endMs) {
					sample.activeWordIndex = w;
					const auto wSpan = std::max<qint64>(1, word.endMs - word.startMs);
					sample.wordProgress = std::clamp(
						static_cast<double>(positionMs - word.startMs) / wSpan,
						0.0,
						1.0);
					break;
				}
			}
			break;
		}
	}
	return sample;
}

void LyricsEngine::fetchFromLrcLib(
		const QString &artist,
		const QString &title,
		int durationSec,
		std::function<void(LyricsDocument, bool)> done) {
	QUrlQuery q;
	q.addQueryItem(u"artist_name"_q, artist);
	q.addQueryItem(u"track_name"_q, title);
	if (durationSec > 0) {
		q.addQueryItem(u"duration"_q, QString::number(durationSec));
	}
	QNetworkRequest req(QUrl(
		u"https://lrclib.net/api/get?"_q + q.toString(QUrl::FullyEncoded)));
	req.setRawHeader("User-Agent", "BeyGram-Windows/2.0");
	auto *reply = _nam.get(req);
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto okHttp = (reply->error() == QNetworkReply::NoError);
		reply->deleteLater();
		if (!okHttp) {
			done({}, false);
			return;
		}
		const auto obj = QJsonDocument::fromJson(raw).object();
		const auto synced = obj.value(u"syncedLyrics"_q).toString();
		const auto plain = obj.value(u"plainLyrics"_q).toString();
		const auto body = !synced.isEmpty() ? synced : plain;
		if (body.isEmpty()) {
			done({}, false);
			return;
		}
		done(
			ParseLrc(body, u"lrclib"_q, static_cast<qint64>(durationSec) * 1000),
			true);
	});
}

} // namespace BeyGram::Music
