/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>
#include <QtCore/QTimer>

#include <functional>

namespace BeyGram::Speech {

struct BgSpeechConfig {
	QString language = u"auto"_q;
	QString modelPath;
	bool dictationEnabled = false;
};

class BgSpeechEngine final : public QObject {
public:
	static BgSpeechEngine &Instance();

	explicit BgSpeechEngine(QObject *parent = nullptr);
	~BgSpeechEngine() override;

	void setDataDir(const QString &tdataDir);
	void loadConfig();
	void saveConfig() const;

	[[nodiscard]] const BgSpeechConfig &config() const { return _config; }
	void setConfig(const BgSpeechConfig &cfg);

	[[nodiscard]] QString workerBinaryPath() const;
	[[nodiscard]] bool isWorkerAvailable() const;

	// Non-blocking background transcription of voice messages or recorded
	// dictation audio using local TinyASR / Whisper GGML worker.
	void transcribeFile(
		const QString &audioFilePath,
		std::function<void(bool ok, QString transcriptOrError)> done);
	void cancel();

private:
	QString _tdataDir;
	BgSpeechConfig _config;
	QProcess _worker;
	QTimer _timeout;
	std::function<void(bool, QString)> _done;

};

} // namespace BeyGram::Speech
