/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <optional>

namespace Core::BeyGramOta {

inline constexpr auto kMaxManifest = 16 * 1024;
inline constexpr auto kMaxSignature = 1024;
inline constexpr qint64 kMaxArchive = 256 * 1024 * 1024;
inline constexpr auto kArchiveName = "BeyGram-win64-portable.zip";
inline constexpr auto kManifestName = "BeyGram-win64-update.json";
inline constexpr auto kSignatureName = "BeyGram-win64-update.json.sig";

struct Manifest {
	QString tag;
	QString version;
	qint64 build = 0;
	qint64 size = 0;
	QByteArray sha256;
};

[[nodiscard]] bool VersionAtLeast(const QString &version, const QString &minimum);
[[nodiscard]] bool IsChannel(const QString &channel);
[[nodiscard]] qint64 TagBuild(const QString &tag, const QString &channel);
[[nodiscard]] std::optional<Manifest> VerifyManifest(
	const QByteArray &bytes,
	const QByteArray &signature,
	const QByteArray &publicKey,
	const QString &channel,
	const QString &expectedTag,
	qint64 installedBuild,
	const QString &installedVersion);
[[nodiscard]] bool VerifyArchive(const QByteArray &archive, const Manifest &manifest);

} // namespace Core::BeyGramOta
