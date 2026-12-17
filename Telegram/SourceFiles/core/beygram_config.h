/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QString>

namespace BeyGram::Config {

struct IntegrationConfig {
	QString yandexClientId;
	QString yandexMp3Salt;
	QString yandexLyricsSignKey;
	QString diagnosticsEndpoint;
};

// Loads optional integration keys from process environment variables first,
// then falls back to an optional local non-committed `beygram.env` file in
// the working directory or application directory.
[[nodiscard]] const IntegrationConfig &Current();

void Reload();

[[nodiscard]] bool IsYandexMusicConfigured();
[[nodiscard]] bool IsYandexLyricsConfigured();
[[nodiscard]] bool IsDiagnosticsUploadConfigured();

// Returns a safe diagnostic summary containing only boolean status flags,
// never secret values.
[[nodiscard]] QString RedactedSummary();

} // namespace BeyGram::Config
