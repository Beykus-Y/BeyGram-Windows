/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/features/beygram_diagnostics.h"

#include "beygram/camera/bg_camera_manager.h"
#include "beygram/features/beygram_stealth.h"
#include "beygram/features/beygram_triggers.h"
#include "beygram/music/beygram_music_service.h"
#include "beygram/speech/bg_speech_engine.h"
#include "core/beygram.h"
#include "core/beygram_config.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/power_saving.h"

#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
#include <QtCore/QSysInfo>

namespace BeyGram::Features {

QString RedactSensitiveText(QString input) {
	static const QRegularExpression urlRe(u"https?://\\S+"_q);
	static const QRegularExpression bearerRe(
		u"(Bearer|OAuth)\\s+[A-Za-z0-9._\\-+/=]+"_q,
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression kvSecretRe(
		u"(access_token|refresh_token|secret|password|api_hash|sign_key|mp3_salt)=\\S+"_q,
		QRegularExpression::CaseInsensitiveOption);
	input.replace(urlRe, u"[redacted-url]"_q);
	input.replace(bearerRe, u"\\1 [redacted-token]"_q);
	input.replace(kvSecretRe, u"\\1=[redacted]"_q);
	return input;
}

QString BuildSanitizedDiagnosticsReport(const QStringList &networkLogs) {
	const auto &design = Ui::BeyGram::CurrentDesignProfile();
	const auto &stealth = StealthManager::Instance().policy();
	const auto &triggers = TriggerWordsEngine::Instance().rules();

	QStringList lines;
	lines.push_back(u"=== BeyGram Windows Diagnostic Report ==="_q);
	lines.push_back(u"Timestamp (UTC): %1"_q.arg(
		QDateTime::currentDateTimeUtc().toString(Qt::ISODate)));
	lines.push_back(u"BeyGram Version: %1 (Base %2)"_q.arg(
		QString::fromLatin1(BeyGram::kVersion.utf8()),
		QString::fromLatin1(BeyGram::kBaseVersion.utf8())));
	lines.push_back(u"OS: %1 (%2)"_q.arg(
		QSysInfo::prettyProductName(),
		QSysInfo::currentCpuArchitecture()));
	lines.push_back(u"Design System v2: style=%1"_q.arg(
		Ui::BeyGram::DesignStyleId(design.style)));
	lines.push_back(u"Integrations: %1"_q.arg(
		BeyGram::Config::RedactedSummary()));
	lines.push_back(u"Stealth 2.0: enabled=%1, ghost=%2, bg_speech=%3, bg_camera2=%4"_q
		.arg(stealth.enabled ? u"yes"_q : u"no"_q)
		.arg(stealth.ghostOnlineMode ? u"yes"_q : u"no"_q)
		.arg(stealth.experimentalBgSpeech ? u"yes"_q : u"no"_q)
		.arg(stealth.experimentalBgCamera2 ? u"yes"_q : u"no"_q));
	lines.push_back(u"Trigger Words Rules: %1"_q.arg(triggers.size()));
	const auto &musicModel = BeyGram::Music::BeyGramMusicService::Instance().model();
	lines.push_back(u"Music Service: queue=%1, playing=%2, eq=%3, bg_mix=%4"_q
		.arg(musicModel.queue().size())
		.arg(musicModel.isPlaying() ? u"yes"_q : u"no"_q)
		.arg(musicModel.equalizer().enabled ? u"on"_q : u"off"_q)
		.arg(musicModel.bgMix().enabled ? u"on"_q : u"off"_q));
	lines.push_back(u"BG Camera 2 Video Devices: %1 | BG Speech Worker: %2 | PowerSaving(ChatEffects): %3"_q
		.arg(BeyGram::Camera::BgCameraManager::Instance().enumerateVideoDevices().size())
		.arg(BeyGram::Speech::BgSpeechEngine::Instance().isWorkerAvailable() ? u"ready"_q : u"missing"_q)
		.arg(PowerSaving::On(PowerSaving::kChatEffects) ? u"on"_q : u"off"_q));

	if (!networkLogs.isEmpty()) {
		lines.push_back(u"--- Sanitized Network Events ---"_q);
		for (const auto &entry : networkLogs) {
			lines.push_back(RedactSensitiveText(entry));
		}
	}

	return RedactSensitiveText(lines.join(QLatin1Char('\n')));
}

} // namespace BeyGram::Features
