/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace Core::BeyGramOta {

[[nodiscard]] bool PlainFile(const QString &path);
[[nodiscard]] bool PlainDirectory(const QString &path);
// For an existing destination, compare every byte and reject extra paths.
// For a new destination, write only to an updater-owned fresh directory.
[[nodiscard]] bool CheckOrExtractZip(
	const QByteArray &verifiedZip,
	const QString &destination,
	bool extract);

} // namespace Core::BeyGramOta
