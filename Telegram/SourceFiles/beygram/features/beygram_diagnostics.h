/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

namespace BeyGram::Features {

// Builds a sanitized, secret-free diagnostic report safe to copy or share.
[[nodiscard]] QString BuildSanitizedDiagnosticsReport(
	const QStringList &networkLogs = {});

[[nodiscard]] QString RedactSensitiveText(QString input);

} // namespace BeyGram::Features
