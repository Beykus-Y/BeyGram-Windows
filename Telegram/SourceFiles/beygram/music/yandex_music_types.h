/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QString>

#include <vector>

namespace BeyGram::Music {

struct YandexDeviceCode {
	QString deviceCode;
	QString userCode;
	QString verificationUrl;
	int intervalSeconds = 5;
	int expiresInSeconds = 300;
};

struct YandexAuthSession {
	QString accessToken;
	QString refreshToken;
	qint64 expiresAtEpochSec = 0;
	QString uid;
	QString login;
	QString displayName;
	bool hasPlus = false;

	[[nodiscard]] bool valid() const {
		return !accessToken.isEmpty();
	}
};

struct YandexArtist {
	QString id;
	QString name;
};

struct YandexAlbum {
	QString id;
	QString title;
	QString coverUri;
	int year = 0;
	int trackCount = 0;
};

struct YandexTrack {
	QString id;
	QString title;
	std::vector<YandexArtist> artists;
	YandexAlbum album;
	int durationMs = 0;
	QString coverUri;
	bool available = true;
	bool hasLyrics = false;
	bool liked = false;

	[[nodiscard]] QString artistsDisplay() const;
	[[nodiscard]] QString coverUrl(int sizePx = 400) const;
};

struct YandexPlaylist {
	QString uid;
	QString kind;
	QString title;
	int trackCount = 0;
	QString coverUri;
	std::vector<YandexTrack> tracks;
};

struct YandexLyrics {
	QString trackId;
	QString rawLrc;
	QString source;
	bool synced = false;
};

struct YandexWaveBatch {
	QString batchId;
	QString stationId;
	std::vector<YandexTrack> tracks;
};

struct YandexSearchResult {
	std::vector<YandexTrack> tracks;
	std::vector<YandexAlbum> albums;
	std::vector<YandexArtist> artists;
	std::vector<YandexPlaylist> playlists;
};

enum class YandexErrorKind {
	None,
	NotConfigured,
	Unauthorized,
	RateLimited,
	GeoRestricted,
	Network,
	InvalidResponse,
};

struct YandexApiError {
	YandexErrorKind kind = YandexErrorKind::None;
	int httpStatus = 0;
	QString message;

	[[nodiscard]] bool ok() const {
		return kind == YandexErrorKind::None;
	}
};

} // namespace BeyGram::Music
