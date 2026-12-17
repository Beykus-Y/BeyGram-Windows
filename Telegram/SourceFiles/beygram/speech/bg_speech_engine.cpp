/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/speech/bg_speech_engine.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace BeyGram::Speech {

BgSpeechEngine &BgSpeechEngine::Instance() {
	static BgSpeechEngine instance;
	return instance;
}

BgSpeechEngine::BgSpeechEngine(QObject *parent)
: QObject(parent)
, _worker(this)
, _timeout(this) {
	_timeout.setSingleShot(true);
	_timeout.setInterval(45000);
	QObject::connect(&_timeout, &QTimer::timeout, this, [this] {
		cancel();
		if (_done) {
			auto cb = std::move(_done);
			_done = nullptr;
			cb(false, u"Speech transcription timed out"_q);
		}
	});
	QObject::connect(
		&_worker,
		&QProcess::finished,
		this,
		[this](int exitCode, QProcess::ExitStatus status) {
			_timeout.stop();
			if (!_done) {
				return;
			}
			auto cb = std::move(_done);
			_done = nullptr;
			if (status == QProcess::NormalExit && exitCode == 0) {
				cb(true, QString::fromUtf8(_worker.readAllStandardOutput()).trimmed());
			} else {
				cb(false, QString::fromUtf8(_worker.readAllStandardError()).trimmed());
			}
		});
}

BgSpeechEngine::~BgSpeechEngine() {
	cancel();
}

void BgSpeechEngine::setDataDir(const QString &tdataDir) {
	_tdataDir = tdataDir;
}

void BgSpeechEngine::loadConfig() {
	if (_tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(_tdataDir).filePath(u"beygram-features.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto root = QJsonDocument::fromJson(file.readAll()).object();
	const auto s = root.value(u"bg_speech"_q).toObject();
	if (!s.isEmpty()) {
		_config.language = s.value(u"language"_q).toString(u"auto"_q);
		_config.modelPath = s.value(u"model_path"_q).toString();
		_config.dictationEnabled = s.value(u"dictation_enabled"_q).toBool(false);
	}
}

void BgSpeechEngine::saveConfig() const {
	if (_tdataDir.isEmpty()) {
		return;
	}
	QDir().mkpath(_tdataDir);
	const auto path = QDir(_tdataDir).filePath(u"beygram-features.json"_q);
	QJsonObject root;
	{
		QFile existing(path);
		if (existing.open(QIODevice::ReadOnly)) {
			const auto doc = QJsonDocument::fromJson(existing.readAll());
			if (doc.isObject()) {
				root = doc.object();
			}
		}
	}
	QJsonObject s;
	s.insert(u"language"_q, _config.language);
	s.insert(u"model_path"_q, _config.modelPath);
	s.insert(u"dictation_enabled"_q, _config.dictationEnabled);
	root.insert(u"bg_speech"_q, s);

	QFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

void BgSpeechEngine::setConfig(const BgSpeechConfig &cfg) {
	_config = cfg;
}

QString BgSpeechEngine::workerBinaryPath() const {
	if (_tdataDir.isEmpty()) {
		return QString();
	}
	const auto tiny = QDir(_tdataDir).filePath(u"speech/tinyasr.exe"_q);
	if (QFile::exists(tiny)) {
		return tiny;
	}
	return QDir(_tdataDir).filePath(u"speech/whisper-cli.exe"_q);
}

bool BgSpeechEngine::isWorkerAvailable() const {
	const auto bin = workerBinaryPath();
	return !bin.isEmpty() && QFile::exists(bin);
}

void BgSpeechEngine::transcribeFile(
		const QString &audioFilePath,
		std::function<void(bool, QString)> done) {
	cancel();
	if (!isWorkerAvailable()) {
		done(false, u"Local BG Speech worker (tinyasr.exe / whisper-cli.exe) not found"_q);
		return;
	}
	_done = std::move(done);
	QStringList args = {
		u"-f"_q, audioFilePath,
		u"-l"_q, _config.language.isEmpty() ? u"auto"_q : _config.language,
		u"--no-timestamps"_q,
	};
	if (!_config.modelPath.isEmpty()) {
		args << u"-m"_q << _config.modelPath;
	}
	_timeout.start();
	_worker.start(workerBinaryPath(), args);
}

void BgSpeechEngine::cancel() {
	_timeout.stop();
	if (_worker.state() != QProcess::NotRunning) {
		_worker.kill();
		_worker.waitForFinished(1000);
	}
}

} // namespace BeyGram::Speech
