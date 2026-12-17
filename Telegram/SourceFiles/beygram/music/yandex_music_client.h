/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "beygram/music/yandex_music_types.h"

#include <QtCore/QObject>
#include <QtNetwork/QNetworkAccessManager>

#include <functional>

namespace BeyGram::Music {

class YandexMusicClient final : public QObject {
public:
	explicit YandexMusicClient(QObject *parent = nullptr);
	~YandexMusicClient() override;

	[[nodiscard]] bool isConfigured() const;
	[[nodiscard]] bool isAuthenticated() const;
	[[nodiscard]] const YandexAuthSession &session() const;

	bool loadSession(const QString &tdataDir);
	bool saveSession(const QString &tdataDir) const;
	void clearSession(const QString &tdataDir);

	// OAuth Device Flow (https://oauth.yandex.ru)
	void requestDeviceCode(
		std::function<void(YandexDeviceCode, YandexApiError)> done);
	void pollDeviceToken(
		const QString &deviceCode,
		std::function<void(YandexAuthSession, YandexApiError)> done);

	// Account & Library
	void fetchAccountStatus(
		std::function<void(YandexAuthSession, YandexApiError)> done);
	void search(
		const QString &query,
		std::function<void(YandexSearchResult, YandexApiError)> done);
	void fetchLikedTracks(
		std::function<void(std::vector<YandexTrack>, YandexApiError)> done);
	void fetchPlaylists(
		std::function<void(std::vector<YandexPlaylist>, YandexApiError)> done);
	void fetchMyWave(
		const QString &queueLastTrackId,
		std::function<void(YandexWaveBatch, YandexApiError)> done);
	void sendWaveFeedback(
		const QString &stationId,
		const QString &batchId,
		const QString &type,
		const QString &trackId,
		int totalPlayedSec = 0);
	void setTrackLiked(
		const QString &trackId,
		bool liked,
		std::function<void(YandexApiError)> done);

	// Direct Audio & Synced Lyrics
	void resolveStreamUrl(
		const QString &trackId,
		std::function<void(QString url, YandexApiError)> done);
	void fetchLyrics(
		const QString &trackId,
		std::function<void(YandexLyrics, YandexApiError)> done);

private:
	[[nodiscard]] QNetworkRequest makeApiRequest(const QString &path) const;
	[[nodiscard]] YandexApiError classifyReplyError(
		QNetworkReply *reply,
		const QByteArray &body) const;

	QNetworkAccessManager _nam;
	YandexAuthSession _session;

};

} // namespace BeyGram::Music
