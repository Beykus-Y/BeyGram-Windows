/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "core/beygram_config.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QTextStream>

namespace BeyGram::Config {
namespace {

QMutex gConfigMutex;
IntegrationConfig gConfig;
bool gLoaded = false;

[[nodiscard]] QString StripQuotes(QString value) {
	value = value.trimmed();
	if (value.size() >= 2) {
		const auto first = value.front();
		const auto last = value.back();
		if ((first == QLatin1Char('"') && last == QLatin1Char('"'))
			|| (first == QLatin1Char('\'') && last == QLatin1Char('\''))) {
			return value.mid(1, value.size() - 2);
		}
	}
	return value;
}

[[nodiscard]] QHash<QString, QString> ParseEnvFile(const QString &path) {
	QHash<QString, QString> result;
	QFile file(path);
	if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return result;
	}
	QTextStream stream(&file);
	while (!stream.atEnd()) {
		const auto line = stream.readLine().trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
			continue;
		}
		const auto eqIndex = line.indexOf(QLatin1Char('='));
		if (eqIndex <= 0) {
			continue;
		}
		const auto key = line.left(eqIndex).trimmed();
		const auto value = StripQuotes(line.mid(eqIndex + 1));
		if (!key.isEmpty() && !value.isEmpty()) {
			result.insert(key, value);
		}
	}
	return result;
}

[[nodiscard]] QString ResolveKey(
		const QProcessEnvironment &env,
		const QHash<QString, QString> &fileValues,
		std::initializer_list<const char*> candidates) {
	for (const auto *rawKey : candidates) {
		const auto key = QString::fromLatin1(rawKey);
		const auto envVal = env.value(key).trimmed();
		if (!envVal.isEmpty()) {
			return envVal;
		}
		const auto fileVal = fileValues.value(key).trimmed();
		if (!fileVal.isEmpty()) {
			return fileVal;
		}
	}
	return QString();
}

void LoadLocked() {
	const auto env = QProcessEnvironment::systemEnvironment();
	QHash<QString, QString> fileValues;

	const auto cwdEnv = QDir::current().filePath(u"beygram.env"_q);
	if (QFile::exists(cwdEnv)) {
		fileValues = ParseEnvFile(cwdEnv);
	} else if (QCoreApplication::instance()) {
		const auto appEnv = QDir(QCoreApplication::applicationDirPath())
			.filePath(u"beygram.env"_q);
		if (QFile::exists(appEnv)) {
			fileValues = ParseEnvFile(appEnv);
		}
	}

	gConfig.yandexClientId = ResolveKey(
		env,
		fileValues,
		{ "YANDEX_MUSIC_CLIENT_ID", "OAUTH_CLIENT_ID" });
	gConfig.yandexMp3Salt = ResolveKey(
		env,
		fileValues,
		{ "YANDEX_MUSIC_MP3_SALT", "MP3_SALT" });
	gConfig.yandexLyricsSignKey = ResolveKey(
		env,
		fileValues,
		{ "YANDEX_MUSIC_SIGN_KEY", "SIGN_KEY" });
	gConfig.diagnosticsEndpoint = ResolveKey(
		env,
		fileValues,
		{ "BEYGRAM_DIAGNOSTICS_ENDPOINT" });

	gLoaded = true;
}

} // namespace

const IntegrationConfig &Current() {
	QMutexLocker locker(&gConfigMutex);
	if (!gLoaded) {
		LoadLocked();
	}
	return gConfig;
}

void Reload() {
	QMutexLocker locker(&gConfigMutex);
	LoadLocked();
}

bool IsYandexMusicConfigured() {
	const auto &cfg = Current();
	return !cfg.yandexClientId.isEmpty() && !cfg.yandexMp3Salt.isEmpty();
}

bool IsYandexLyricsConfigured() {
	const auto &cfg = Current();
	return IsYandexMusicConfigured() && !cfg.yandexLyricsSignKey.isEmpty();
}

bool IsDiagnosticsUploadConfigured() {
	return !Current().diagnosticsEndpoint.isEmpty();
}

QString RedactedSummary() {
	const auto &cfg = Current();
	return u"yandex_client=%1, yandex_salt=%2, yandex_lyrics_key=%3, diag_endpoint=%4"_q
		.arg(cfg.yandexClientId.isEmpty() ? u"missing"_q : u"configured"_q)
		.arg(cfg.yandexMp3Salt.isEmpty() ? u"missing"_q : u"configured"_q)
		.arg(cfg.yandexLyricsSignKey.isEmpty() ? u"missing"_q : u"configured"_q)
		.arg(cfg.diagnosticsEndpoint.isEmpty() ? u"disabled"_q : u"configured"_q);
}

} // namespace BeyGram::Config
