/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/music/yandex_music_client.h"

#include "core/beygram_config.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QXmlStreamReader>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif // Q_OS_WIN

namespace BeyGram::Music {
namespace {

constexpr auto kYandexApiBase = "https://api.music.yandex.net";
constexpr auto kYandexOAuthBase = "https://oauth.yandex.ru";
constexpr auto kUserAgent = "Yandex-Music-API";

[[nodiscard]] QByteArray ProtectSessionBytes(const QByteArray &plain) {
#ifdef Q_OS_WIN
	DATA_BLOB inBlob{
		static_cast<DWORD>(plain.size()),
		reinterpret_cast<BYTE*>(const_cast<char*>(plain.data())),
	};
	DATA_BLOB outBlob{};
	if (::CryptProtectData(
			&inBlob,
			L"BeyGramYandexSession",
			nullptr,
			nullptr,
			nullptr,
			CRYPTPROTECT_UI_FORBIDDEN,
			&outBlob)) {
		QByteArray protectedBytes(
			reinterpret_cast<const char*>(outBlob.pbData),
			static_cast<int>(outBlob.cbData));
		::LocalFree(outBlob.pbData);
		return "DPAPI:" + protectedBytes.toBase64();
	}
#endif // Q_OS_WIN
	return plain;
}

[[nodiscard]] QByteArray UnprotectSessionBytes(const QByteArray &raw) {
#ifdef Q_OS_WIN
	if (raw.startsWith("DPAPI:")) {
		const auto decoded = QByteArray::fromBase64(raw.mid(6));
		DATA_BLOB inBlob{
			static_cast<DWORD>(decoded.size()),
			reinterpret_cast<BYTE*>(const_cast<char*>(decoded.data())),
		};
		DATA_BLOB outBlob{};
		if (::CryptUnprotectData(
				&inBlob,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				CRYPTPROTECT_UI_FORBIDDEN,
				&outBlob)) {
			QByteArray plain(
				reinterpret_cast<const char*>(outBlob.pbData),
				static_cast<int>(outBlob.cbData));
			::LocalFree(outBlob.pbData);
			return plain;
		}
		return {};
	}
#endif // Q_OS_WIN
	return raw;
}

[[nodiscard]] YandexTrack ParseTrack(const QJsonObject &obj) {
	YandexTrack t;
	t.id = obj.value(u"id"_q).toVariant().toString();
	t.title = obj.value(u"title"_q).toString();
	t.durationMs = obj.value(u"durationMs"_q).toInt();
	t.coverUri = obj.value(u"coverUri"_q).toString();
	t.available = obj.value(u"available"_q).toBool(true);

	const auto lyricsInfo = obj.value(u"lyricsInfo"_q).toObject();
	t.hasLyrics = lyricsInfo.value(u"hasAvailableSyncLyrics"_q).toBool(false)
		|| lyricsInfo.value(u"hasAvailableTextLyrics"_q).toBool(false);

	const auto artists = obj.value(u"artists"_q).toArray();
	for (const auto &item : artists) {
		const auto ao = item.toObject();
		t.artists.push_back({
			ao.value(u"id"_q).toVariant().toString(),
			ao.value(u"name"_q).toString(),
		});
	}

	const auto albums = obj.value(u"albums"_q).toArray();
	if (!albums.isEmpty()) {
		const auto al = albums.first().toObject();
		t.album.id = al.value(u"id"_q).toVariant().toString();
		t.album.title = al.value(u"title"_q).toString();
		t.album.coverUri = al.value(u"coverUri"_q).toString();
		t.album.year = al.value(u"year"_q).toInt();
		t.album.trackCount = al.value(u"trackCount"_q).toInt();
		if (t.coverUri.isEmpty()) {
			t.coverUri = t.album.coverUri;
		}
	}
	return t;
}

} // namespace

QString YandexTrack::artistsDisplay() const {
	QStringList names;
	names.reserve(static_cast<int>(artists.size()));
	for (const auto &a : artists) {
		if (!a.name.isEmpty()) {
			names.push_back(a.name);
		}
	}
	return names.join(u", "_q);
}

QString YandexTrack::coverUrl(int sizePx) const {
	if (coverUri.isEmpty()) {
		return QString();
	}
	auto uri = coverUri;
	uri.replace(u"%%"_q, u"%1x%1"_q.arg(sizePx));
	if (!uri.startsWith(u"http"_q)) {
		uri.prepend(u"https://"_q);
	}
	return uri;
}

YandexMusicClient::YandexMusicClient(QObject *parent)
: QObject(parent) {
}

YandexMusicClient::~YandexMusicClient() = default;

bool YandexMusicClient::isConfigured() const {
	return BeyGram::Config::IsYandexMusicConfigured();
}

bool YandexMusicClient::isAuthenticated() const {
	return _session.valid();
}

const YandexAuthSession &YandexMusicClient::session() const {
	return _session;
}

bool YandexMusicClient::loadSession(const QString &tdataDir) {
	QFile file(QDir(tdataDir).filePath(u"beygram-yandex.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return false;
	}
	const auto plain = UnprotectSessionBytes(file.readAll());
	const auto doc = QJsonDocument::fromJson(plain);
	if (!doc.isObject()) {
		return false;
	}
	const auto obj = doc.object();
	_session.accessToken = obj.value(u"access_token"_q).toString();
	_session.refreshToken = obj.value(u"refresh_token"_q).toString();
	_session.expiresAtEpochSec = obj.value(u"expires_at"_q).toInteger();
	_session.uid = obj.value(u"uid"_q).toString();
	_session.login = obj.value(u"login"_q).toString();
	_session.displayName = obj.value(u"display_name"_q).toString();
	_session.hasPlus = obj.value(u"has_plus"_q).toBool();
	return _session.valid();
}

bool YandexMusicClient::saveSession(const QString &tdataDir) const {
	QDir().mkpath(tdataDir);
	QFile file(QDir(tdataDir).filePath(u"beygram-yandex.json"_q));
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	QJsonObject obj;
	obj.insert(u"access_token"_q, _session.accessToken);
	obj.insert(u"refresh_token"_q, _session.refreshToken);
	obj.insert(u"expires_at"_q, _session.expiresAtEpochSec);
	obj.insert(u"uid"_q, _session.uid);
	obj.insert(u"login"_q, _session.login);
	obj.insert(u"display_name"_q, _session.displayName);
	obj.insert(u"has_plus"_q, _session.hasPlus);
	file.write(ProtectSessionBytes(
		QJsonDocument(obj).toJson(QJsonDocument::Compact)));
	return true;
}

void YandexMusicClient::clearSession(const QString &tdataDir) {
	_session = {};
	QFile::remove(QDir(tdataDir).filePath(u"beygram-yandex.json"_q));
}

QNetworkRequest YandexMusicClient::makeApiRequest(const QString &path) const {
	QNetworkRequest req(QUrl(QString::fromLatin1(kYandexApiBase) + path));
	req.setRawHeader("User-Agent", kUserAgent);
	req.setRawHeader("X-Yandex-Music-Client", "YandexMusicAndroid/24023621");
	if (!_session.accessToken.isEmpty()) {
		req.setRawHeader(
			"Authorization",
			("OAuth " + _session.accessToken).toUtf8());
	}
	return req;
}

YandexApiError YandexMusicClient::classifyReplyError(
		QNetworkReply *reply,
		const QByteArray &body) const {
	const auto status = reply->attribute(
		QNetworkRequest::HttpStatusCodeAttribute).toInt();
	if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300) {
		return {};
	}
	YandexApiError err;
	err.httpStatus = status;
	if (status == 401 || status == 403) {
		err.kind = YandexErrorKind::Unauthorized;
		err.message = u"Authorization required or expired"_q;
	} else if (status == 429) {
		err.kind = YandexErrorKind::RateLimited;
		err.message = u"Yandex Music rate limit reached"_q;
	} else if (status == 451) {
		err.kind = YandexErrorKind::GeoRestricted;
		err.message = u"Content unavailable in current region"_q;
	} else if (reply->error() != QNetworkReply::NoError && status == 0) {
		err.kind = YandexErrorKind::Network;
		err.message = reply->errorString();
	} else {
		err.kind = YandexErrorKind::InvalidResponse;
		err.message = QString::fromUtf8(body.left(240));
	}
	return err;
}

void YandexMusicClient::requestDeviceCode(
		std::function<void(YandexDeviceCode, YandexApiError)> done) {
	if (!isConfigured()) {
		done({}, { YandexErrorKind::NotConfigured, 0, u"Yandex OAuth client_id is not configured"_q });
		return;
	}
	QNetworkRequest req(QUrl(QString::fromLatin1(kYandexOAuthBase) + u"/device/code"_q));
	req.setHeader(
		QNetworkRequest::ContentTypeHeader,
		u"application/x-www-form-urlencoded"_q);
	QUrlQuery body;
	body.addQueryItem(u"client_id"_q, BeyGram::Config::Current().yandexClientId);
	auto *reply = _nam.post(req, body.toString(QUrl::FullyEncoded).toUtf8());
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto obj = QJsonDocument::fromJson(raw).object();
		YandexDeviceCode code;
		code.deviceCode = obj.value(u"device_code"_q).toString();
		code.userCode = obj.value(u"user_code"_q).toString();
		code.verificationUrl = obj.value(u"verification_url"_q).toString();
		code.intervalSeconds = obj.value(u"interval"_q).toInt(5);
		code.expiresInSeconds = obj.value(u"expires_in"_q).toInt(300);
		done(std::move(code), {});
	});
}

void YandexMusicClient::pollDeviceToken(
		const QString &deviceCode,
		std::function<void(YandexAuthSession, YandexApiError)> done) {
	if (!isConfigured()) {
		done({}, { YandexErrorKind::NotConfigured, 0, u"Yandex OAuth client_id is not configured"_q });
		return;
	}
	QNetworkRequest req(QUrl(QString::fromLatin1(kYandexOAuthBase) + u"/token"_q));
	req.setHeader(
		QNetworkRequest::ContentTypeHeader,
		u"application/x-www-form-urlencoded"_q);
	QUrlQuery body;
	body.addQueryItem(u"grant_type"_q, u"device_code"_q);
	body.addQueryItem(u"code"_q, deviceCode);
	body.addQueryItem(u"client_id"_q, BeyGram::Config::Current().yandexClientId);
	auto *reply = _nam.post(req, body.toString(QUrl::FullyEncoded).toUtf8());
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto obj = QJsonDocument::fromJson(raw).object();
		const auto access = obj.value(u"access_token"_q).toString();
		if (!access.isEmpty()) {
			_session.accessToken = access;
			_session.refreshToken = obj.value(u"refresh_token"_q).toString();
			const auto expiresIn = obj.value(u"expires_in"_q).toInteger();
			_session.expiresAtEpochSec = QDateTime::currentSecsSinceEpoch() + expiresIn;
			reply->deleteLater();
			fetchAccountStatus(std::move(done));
			return;
		}
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		done({}, err.ok()
			? YandexApiError{ YandexErrorKind::InvalidResponse, 0, obj.value(u"error"_q).toString() }
			: err);
	});
}

void YandexMusicClient::fetchAccountStatus(
		std::function<void(YandexAuthSession, YandexApiError)> done) {
	auto *reply = _nam.get(makeApiRequest(u"/account/status"_q));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto result = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toObject();
		const auto account = result.value(u"account"_q).toObject();
		_session.uid = account.value(u"uid"_q).toVariant().toString();
		_session.login = account.value(u"login"_q).toString();
		_session.displayName = account.value(u"displayName"_q).toString();
		_session.hasPlus = result.value(u"plus"_q)
			.toObject()
			.value(u"hasPlus"_q)
			.toBool();
		done(_session, {});
	});
}

void YandexMusicClient::search(
		const QString &query,
		std::function<void(YandexSearchResult, YandexApiError)> done) {
	QUrlQuery q;
	q.addQueryItem(u"text"_q, query);
	q.addQueryItem(u"type"_q, u"all"_q);
	q.addQueryItem(u"page"_q, u"0"_q);
	auto *reply = _nam.get(
		makeApiRequest(u"/search?"_q + q.toString(QUrl::FullyEncoded)));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto result = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toObject();
		YandexSearchResult out;
		for (const auto &item : result.value(u"tracks"_q).toObject().value(u"results"_q).toArray()) {
			out.tracks.push_back(ParseTrack(item.toObject()));
		}
		for (const auto &item : result.value(u"albums"_q).toObject().value(u"results"_q).toArray()) {
			const auto ao = item.toObject();
			out.albums.push_back({
				ao.value(u"id"_q).toVariant().toString(),
				ao.value(u"title"_q).toString(),
				ao.value(u"coverUri"_q).toString(),
				ao.value(u"year"_q).toInt(),
				ao.value(u"trackCount"_q).toInt(),
			});
		}
		for (const auto &item : result.value(u"artists"_q).toObject().value(u"results"_q).toArray()) {
			const auto ao = item.toObject();
			out.artists.push_back({
				ao.value(u"id"_q).toVariant().toString(),
				ao.value(u"name"_q).toString(),
			});
		}
		done(std::move(out), {});
	});
}

void YandexMusicClient::fetchLikedTracks(
		std::function<void(std::vector<YandexTrack>, YandexApiError)> done) {
	if (_session.uid.isEmpty()) {
		done({}, { YandexErrorKind::Unauthorized, 401, u"Not signed in"_q });
		return;
	}
	auto *reply = _nam.get(
		makeApiRequest(u"/users/%1/likes/tracks"_q.arg(_session.uid)));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto tracksArr = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toObject()
			.value(u"library"_q)
			.toObject()
			.value(u"tracks"_q)
			.toArray();
		QStringList ids;
		for (const auto &item : tracksArr) {
			const auto id = item.toObject().value(u"id"_q).toVariant().toString();
			if (!id.isEmpty()) {
				ids.push_back(id);
			}
			if (ids.size() >= 100) {
				break;
			}
		}
		if (ids.isEmpty()) {
			done({}, {});
			return;
		}
		auto req = makeApiRequest(u"/tracks"_q);
		req.setHeader(
			QNetworkRequest::ContentTypeHeader,
			u"application/x-www-form-urlencoded"_q);
		QUrlQuery body;
		body.addQueryItem(u"track-ids"_q, ids.join(QLatin1Char(',')));
		auto *metaReply = _nam.post(
			req,
			body.toString(QUrl::FullyEncoded).toUtf8());
		QObject::connect(metaReply, &QNetworkReply::finished, this, [=] {
			const auto mRaw = metaReply->readAll();
			const auto mErr = classifyReplyError(metaReply, mRaw);
			metaReply->deleteLater();
			if (!mErr.ok()) {
				done({}, mErr);
				return;
			}
			std::vector<YandexTrack> tracks;
			const auto arr = QJsonDocument::fromJson(mRaw)
				.object()
				.value(u"result"_q)
				.toArray();
			for (const auto &item : arr) {
				auto t = ParseTrack(item.toObject());
				t.liked = true;
				tracks.push_back(std::move(t));
			}
			done(std::move(tracks), {});
		});
	});
}

void YandexMusicClient::fetchPlaylists(
		std::function<void(std::vector<YandexPlaylist>, YandexApiError)> done) {
	if (_session.uid.isEmpty()) {
		done({}, { YandexErrorKind::Unauthorized, 401, u"Not signed in"_q });
		return;
	}
	auto *reply = _nam.get(
		makeApiRequest(u"/users/%1/playlists/list"_q.arg(_session.uid)));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		std::vector<YandexPlaylist> playlists;
		const auto arr = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toArray();
		for (const auto &item : arr) {
			const auto po = item.toObject();
			playlists.push_back({
				po.value(u"uid"_q).toVariant().toString(),
				po.value(u"kind"_q).toVariant().toString(),
				po.value(u"title"_q).toString(),
				po.value(u"trackCount"_q).toInt(),
				po.value(u"cover"_q).toObject().value(u"uri"_q).toString(),
				{},
			});
		}
		done(std::move(playlists), {});
	});
}

void YandexMusicClient::fetchMyWave(
		const QString &queueLastTrackId,
		std::function<void(YandexWaveBatch, YandexApiError)> done) {
	auto path = u"/rotor/station/user:onyourwave/tracks?settings2=true"_q;
	if (!queueLastTrackId.isEmpty()) {
		path += u"&queue=%1"_q.arg(queueLastTrackId);
	}
	auto *reply = _nam.get(makeApiRequest(path));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto result = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toObject();
		YandexWaveBatch batch;
		batch.stationId = u"user:onyourwave"_q;
		batch.batchId = result.value(u"batchId"_q).toString();
		const auto seq = result.value(u"sequence"_q).toArray();
		for (const auto &item : seq) {
			const auto trackObj = item.toObject().value(u"track"_q).toObject();
			if (!trackObj.isEmpty()) {
				batch.tracks.push_back(ParseTrack(trackObj));
			}
		}
		done(std::move(batch), {});
	});
}

void YandexMusicClient::sendWaveFeedback(
		const QString &stationId,
		const QString &batchId,
		const QString &type,
		const QString &trackId,
		int totalPlayedSec) {
	auto path = u"/rotor/station/%1/feedback"_q.arg(stationId);
	if (!batchId.isEmpty()) {
		path += u"?batch-id=%1"_q.arg(batchId);
	}
	auto req = makeApiRequest(path);
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	QJsonObject body;
	body.insert(u"type"_q, type);
	body.insert(
		u"timestamp"_q,
		QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
	if (!trackId.isEmpty()) {
		body.insert(u"trackId"_q, trackId);
	}
	if (totalPlayedSec > 0) {
		body.insert(u"totalPlayedSeconds"_q, totalPlayedSec);
	}
	auto *reply = _nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void YandexMusicClient::setTrackLiked(
		const QString &trackId,
		bool liked,
		std::function<void(YandexApiError)> done) {
	if (_session.uid.isEmpty()) {
		done({ YandexErrorKind::Unauthorized, 401, u"Not signed in"_q });
		return;
	}
	const auto action = liked ? u"add-multiple"_q : u"remove"_q;
	auto req = makeApiRequest(
		u"/users/%1/likes/tracks/%2"_q.arg(_session.uid, action));
	req.setHeader(
		QNetworkRequest::ContentTypeHeader,
		u"application/x-www-form-urlencoded"_q);
	QUrlQuery body;
	body.addQueryItem(u"track-ids"_q, trackId);
	auto *reply = _nam.post(req, body.toString(QUrl::FullyEncoded).toUtf8());
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		done(err);
	});
}

void YandexMusicClient::resolveStreamUrl(
		const QString &trackId,
		std::function<void(QString, YandexApiError)> done) {
	if (!isConfigured()) {
		done({}, { YandexErrorKind::NotConfigured, 0, u"Yandex MP3 salt is not configured"_q });
		return;
	}
	auto *reply = _nam.get(
		makeApiRequest(u"/tracks/%1/download-info"_q.arg(trackId)));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto arr = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toArray();
		QString bestUrl;
		int bestBitrate = -1;
		for (const auto &item : arr) {
			const auto obj = item.toObject();
			const auto bitrate = obj.value(u"bitrateInKbps"_q).toInt();
			const auto url = obj.value(u"downloadInfoUrl"_q).toString();
			if (!url.isEmpty() && bitrate > bestBitrate) {
				bestBitrate = bitrate;
				bestUrl = url;
			}
		}
		if (bestUrl.isEmpty()) {
			done({}, { YandexErrorKind::InvalidResponse, 0, u"No downloadInfoUrl"_q });
			return;
		}
		QNetworkRequest xmlReq{ QUrl(bestUrl) };
		xmlReq.setRawHeader("User-Agent", kUserAgent);
		auto *xmlReply = _nam.get(xmlReq);
		QObject::connect(xmlReply, &QNetworkReply::finished, this, [=] {
			const auto xmlRaw = xmlReply->readAll();
			const auto xmlErr = classifyReplyError(xmlReply, xmlRaw);
			xmlReply->deleteLater();
			if (!xmlErr.ok()) {
				done({}, xmlErr);
				return;
			}
			QString host;
			QString path;
			QString ts;
			QString s;
			QXmlStreamReader xml(xmlRaw);
			while (!xml.atEnd()) {
				xml.readNext();
				if (xml.isStartElement()) {
					const auto name = xml.name();
					if (name == u"host"_q) host = xml.readElementText();
					else if (name == u"path"_q) path = xml.readElementText();
					else if (name == u"ts"_q) ts = xml.readElementText();
					else if (name == u"s"_q) s = xml.readElementText();
				}
			}
			if (host.isEmpty() || path.isEmpty() || ts.isEmpty() || s.isEmpty()) {
				done({}, { YandexErrorKind::InvalidResponse, 0, u"Incomplete download XML"_q });
				return;
			}
			const auto salt = BeyGram::Config::Current().yandexMp3Salt;
			const auto signInput = (salt + path.mid(1) + s).toUtf8();
			const auto sign = QString::fromLatin1(
				QCryptographicHash::hash(signInput, QCryptographicHash::Md5)
					.toHex());
			const auto finalUrl = u"https://%1/get-mp3/%2/%3%4"_q
				.arg(host, sign, ts, path);
			done(finalUrl, {});
		});
	});
}

void YandexMusicClient::fetchLyrics(
		const QString &trackId,
		std::function<void(YandexLyrics, YandexApiError)> done) {
	if (!BeyGram::Config::IsYandexLyricsConfigured()) {
		done({}, { YandexErrorKind::NotConfigured, 0, u"Yandex lyrics sign key is not configured"_q });
		return;
	}
	const auto ts = QString::number(QDateTime::currentSecsSinceEpoch());
	const auto signKey = BeyGram::Config::Current().yandexLyricsSignKey.toUtf8();
	const auto payload = (trackId + ts).toUtf8();
	const auto sign = QString::fromLatin1(
		QMessageAuthenticationCode::hash(
			payload,
			signKey,
			QCryptographicHash::Sha256).toBase64());

	QUrlQuery q;
	q.addQueryItem(u"format"_q, u"LRC"_q);
	q.addQueryItem(u"timeStamp"_q, ts);
	q.addQueryItem(u"sign"_q, sign);
	auto *reply = _nam.get(makeApiRequest(
		u"/tracks/%1/lyrics?%2"_q.arg(trackId, q.toString(QUrl::FullyEncoded))));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto err = classifyReplyError(reply, raw);
		reply->deleteLater();
		if (!err.ok()) {
			done({}, err);
			return;
		}
		const auto dlUrl = QJsonDocument::fromJson(raw)
			.object()
			.value(u"result"_q)
			.toObject()
			.value(u"downloadUrl"_q)
			.toString();
		if (dlUrl.isEmpty()) {
			done({}, { YandexErrorKind::InvalidResponse, 0, u"Lyrics downloadUrl missing"_q });
			return;
		}
		auto *lrcReply = _nam.get(QNetworkRequest(QUrl(dlUrl)));
		QObject::connect(lrcReply, &QNetworkReply::finished, this, [=] {
			const auto lrcRaw = lrcReply->readAll();
			const auto lrcErr = classifyReplyError(lrcReply, lrcRaw);
			lrcReply->deleteLater();
			if (!lrcErr.ok()) {
				done({}, lrcErr);
				return;
			}
			YandexLyrics out;
			out.trackId = trackId;
			out.rawLrc = QString::fromUtf8(lrcRaw);
			out.source = u"yandex"_q;
			out.synced = out.rawLrc.contains(QLatin1Char('['));
			done(std::move(out), {});
		});
	});
}

} // namespace BeyGram::Music
