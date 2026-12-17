/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/network/mihomo_manager.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "core/core_settings_proxy.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QUuid>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QTcpServer>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace BeyGram::Network {
namespace {

constexpr auto kMaxLogEntries = 200;
constexpr auto kSelectorGroupName = "BeyGram Telegram";
constexpr auto kTelegramDelayProbeUrl = "https://web.telegram.org/";

[[nodiscard]] QString RandomToken(int chars) {
	return QUuid::createUuid().toString(QUuid::Id128).left(chars);
}

[[nodiscard]] QString SanitizeText(QString text) {
	// Strip URLs and potential secrets/tokens from diagnostic logs.
	static const QRegularExpression urlRe(u"https?://\\S+"_q);
	text.replace(urlRe, u"[redacted-url]"_q);
	return text;
}

} // namespace

MihomoManager &MihomoManager::Instance() {
	static MihomoManager instance;
	return instance;
}

MihomoManager::MihomoManager(QObject *parent)
: QObject(parent)
, _process(this)
, _nam(this)
, _reconnectTimer(this)
, _connectingWatchdog(this) {
	_reconnectTimer.setSingleShot(true);
	QObject::connect(&_reconnectTimer, &QTimer::timeout, this, [this] {
		if (!_manualStop && _state != NetworkState::Connected) {
			start();
		}
	});

	_connectingWatchdog.setSingleShot(true);
	_connectingWatchdog.setInterval(8000);
	QObject::connect(&_connectingWatchdog, &QTimer::timeout, this, [this] {
		if (_config.autoSelectBest && _state == NetworkState::Connected) {
			testAllDelays([this] {
				int bestDelay = 999999;
				QString bestNode;
				for (const auto &n : _nodes) {
					if (n.delayMs > 0 && n.delayMs < bestDelay) {
						bestDelay = n.delayMs;
						bestNode = n.name;
					}
				}
				if (!bestNode.isEmpty() && bestNode != _config.selectedNode) {
					selectNode(bestNode);
				}
			});
		}
	});

	QObject::connect(
		&_process,
		&QProcess::finished,
		this,
		[this](int exitCode, QProcess::ExitStatus status) {
			appendSanitizedLog(u"Core exited (code=%1, crash=%2)"_q
				.arg(exitCode)
				.arg(status == QProcess::CrashExit ? u"yes"_q : u"no"_q));
			if (!_manualStop) {
				_state = NetworkState::Error;
				scheduleReconnect();
			} else {
				_state = NetworkState::Disconnected;
			}
		});
}

MihomoManager::~MihomoManager() {
	stop();
}

void MihomoManager::setDataDir(const QString &tdataDir) {
	_tdataDir = tdataDir;
}

void MihomoManager::loadSettings() {
	if (_tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(_tdataDir).filePath(u"beygram-network.json"_q));
	if (file.open(QIODevice::ReadOnly)) {
		const auto obj = QJsonDocument::fromJson(file.readAll()).object();
		_config.subscriptionUrl = obj.value(u"subscription_url"_q).toString();
		_config.selectedNode = obj.value(u"selected_node"_q).toString();
		_config.autoConnect = obj.value(u"auto_connect"_q).toBool(false);
		_config.autoSelectBest = obj.value(u"auto_select_best"_q).toBool(false);
		_config.coreVersion = obj.value(u"core_version"_q).toString();
		_hwid = obj.value(u"hwid"_q).toString();
		_loopback.socksUsername = obj.value(u"socks_user"_q).toString();
		_loopback.socksPassword = obj.value(u"socks_pass"_q).toString();
	}
	ensureLoopbackCredentials();
}

void MihomoManager::saveSettings() const {
	if (_tdataDir.isEmpty()) {
		return;
	}
	const auto dir = QDir(_tdataDir);
	dir.mkpath(u"mihomo"_q);
	QFile file(dir.filePath(u"beygram-network.json"_q));
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return;
	}
	QJsonObject obj;
	obj.insert(u"subscription_url"_q, _config.subscriptionUrl);
	obj.insert(u"selected_node"_q, _config.selectedNode);
	obj.insert(u"auto_connect"_q, _config.autoConnect);
	obj.insert(u"auto_select_best"_q, _config.autoSelectBest);
	obj.insert(u"core_version"_q, _config.coreVersion);
	obj.insert(u"hwid"_q, _hwid);
	obj.insert(u"socks_user"_q, _loopback.socksUsername);
	obj.insert(u"socks_pass"_q, _loopback.socksPassword);
	file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QString MihomoManager::coreBinaryPath() const {
	if (_tdataDir.isEmpty()) {
		return QString();
	}
#ifdef Q_OS_WIN
	return QDir(_tdataDir).filePath(u"mihomo/mihomo.exe"_q);
#else
	return QDir(_tdataDir).filePath(u"mihomo/mihomo"_q);
#endif // Q_OS_WIN
}

bool MihomoManager::isCorePresent() const {
	const auto path = coreBinaryPath();
	return !path.isEmpty() && QFile::exists(path);
}

bool MihomoManager::VerifyFileSha256(
		const QString &filePath,
		const QString &expectedHexSha256) {
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)) {
		return false;
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	if (!hash.addData(&file)) {
		return false;
	}
	const auto actual = QString::fromLatin1(hash.result().toHex()).toLower();
	return actual == expectedHexSha256.trimmed().toLower();
}

void MihomoManager::ensureLoopbackCredentials() {
	if (_hwid.isEmpty()) {
		_hwid = QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	if (_loopback.socksUsername.isEmpty()) {
		_loopback.socksUsername = u"bg_"_q + RandomToken(8);
	}
	if (_loopback.socksPassword.isEmpty()) {
		_loopback.socksPassword = RandomToken(16);
	}
	_loopback.controllerSecret = RandomToken(20);
}

int MihomoManager::FindFreeLoopbackPort() {
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)) {
		return 0;
	}
	return server.serverPort();
}

bool MihomoManager::start(QString *outError) {
	if (!isCorePresent()) {
		_state = NetworkState::Error;
		const auto msg = u"Mihomo core binary not found"_q;
		if (outError) {
			*outError = msg;
		}
		appendSanitizedLog(msg);
		return false;
	}
	const auto profilePath = QDir(_tdataDir).filePath(u"mihomo/profile.yaml"_q);
	if (!QFile::exists(profilePath)) {
		_state = NetworkState::Error;
		const auto msg = u"No normalized Mihomo profile found"_q;
		if (outError) {
			*outError = msg;
		}
		appendSanitizedLog(msg);
		return false;
	}

	stop();
	_manualStop = false;
	ensureLoopbackCredentials();
	_loopback.socksPort = FindFreeLoopbackPort();
	_loopback.controllerPort = FindFreeLoopbackPort();
	if (_loopback.socksPort <= 0 || _loopback.controllerPort <= 0) {
		_state = NetworkState::Error;
		const auto msg = u"Failed to allocate free loopback ports"_q;
		if (outError) {
			*outError = msg;
		}
		return false;
	}

	// Re-normalize stored raw profile with fresh loopback ports & secret.
	QFile rawFile(QDir(_tdataDir).filePath(u"mihomo/raw_profile.txt"_q));
	if (rawFile.open(QIODevice::ReadOnly)) {
		const auto norm = MihomoProfile::Normalize(
			QString::fromUtf8(rawFile.readAll()),
			_loopback);
		if (norm.valid) {
			QFile outYaml(profilePath);
			if (outYaml.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
				outYaml.write(norm.yamlContent.toUtf8());
			}
			_nodes.clear();
			for (const auto &n : norm.nodeNames) {
				_nodes.push_back({ n, -1 });
			}
		}
	}

	_state = NetworkState::Connecting;
	_process.setProgram(coreBinaryPath());
	_process.setArguments({
		u"-d"_q,
		QDir(_tdataDir).filePath(u"mihomo"_q),
		u"-f"_q,
		profilePath,
	});
	_process.start();
	if (!_process.waitForStarted(3000)) {
		_state = NetworkState::Error;
		const auto msg = u"Failed to start Mihomo process"_q;
		if (outError) {
			*outError = msg;
		}
		appendSanitizedLog(msg);
		return false;
	}

	attachToWindowsJobObject();
	_state = NetworkState::Connected;
	_reconnectAttempt = 0;
	applyLoopbackProxyToTelegram();
	appendSanitizedLog(u"Mihomo started on loopback socks:%1"_q.arg(
		_loopback.socksPort));
	if (!_config.selectedNode.isEmpty()) {
		selectNode(_config.selectedNode);
	}
	return true;
}

void MihomoManager::stop() {
	_manualStop = true;
	_reconnectTimer.stop();
	_connectingWatchdog.stop();
	if (_process.state() != QProcess::NotRunning) {
		_process.terminate();
		if (!_process.waitForFinished(1500)) {
			_process.kill();
			_process.waitForFinished(1000);
		}
	}
	releaseWindowsJobObject();
	restorePreviousTelegramProxy();
	_state = NetworkState::Disconnected;
}

void MihomoManager::applyLoopbackProxyToTelegram() {
	if (!Core::IsAppLaunched() || _loopback.socksPort <= 0) {
		return;
	}
	if (!_telegramProxyApplied) {
		const auto &proxySettings = Core::App().settings().proxy();
		_previousProxy = proxySettings.selected();
		_previousProxySettings = proxySettings.settings();
		_telegramProxyApplied = true;
	}
	MTP::ProxyData proxy;
	proxy.type = MTP::ProxyData::Type::Socks5;
	proxy.host = u"127.0.0.1"_q;
	proxy.port = static_cast<uint32>(_loopback.socksPort);
	proxy.user = _loopback.socksUsername;
	proxy.password = _loopback.socksPassword;
	Core::App().setCurrentProxy(proxy, MTP::ProxyData::Settings::Enabled);
}

void MihomoManager::restorePreviousTelegramProxy() {
	if (!_telegramProxyApplied || !Core::IsAppLaunched()) {
		_telegramProxyApplied = false;
		return;
	}
	_telegramProxyApplied = false;
	Core::App().setCurrentProxy(_previousProxy, _previousProxySettings);
}

void MihomoManager::restart() {
	stop();
	start();
}

void MihomoManager::importSubscriptionUrl(
		const QString &url,
		std::function<void(bool, QString)> done) {
	const auto parsed = QUrl(url.trimmed());
	if (!parsed.isValid() || parsed.scheme().isEmpty()) {
		done(false, u"Invalid subscription URL"_q);
		return;
	}
	_config.subscriptionUrl = url.trimmed();
	saveSettings();

	QNetworkRequest req(parsed);
	req.setRawHeader("User-Agent", "BeyGram-Windows/2.0");
	req.setRawHeader("X-BeyGram-HWID", _hwid.toUtf8());
	auto *reply = _nam.get(req);
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto raw = reply->readAll();
		const auto okNet = (reply->error() == QNetworkReply::NoError);
		const auto errStr = reply->errorString();
		reply->deleteLater();
		if (!okNet) {
			appendSanitizedLog(u"Subscription fetch failed: %1"_q.arg(
				SanitizeText(errStr)));
			done(false, errStr);
			return;
		}
		QString err;
		const auto ok = importRawProfile(QString::fromUtf8(raw), &err);
		done(ok, ok ? u"Subscription imported"_q : err);
	});
}

bool MihomoManager::importRawProfile(
		const QString &rawText,
		QString *outError) {
	ensureLoopbackCredentials();
	LoopbackConfig probe = _loopback;
	if (probe.socksPort <= 0) probe.socksPort = 17891;
	if (probe.controllerPort <= 0) probe.controllerPort = 19091;

	const auto norm = MihomoProfile::Normalize(rawText, probe);
	if (!norm.valid) {
		if (outError) {
			*outError = norm.error;
		}
		return false;
	}

	const auto dir = QDir(_tdataDir);
	dir.mkpath(u"mihomo"_q);
	QFile rawFile(dir.filePath(u"mihomo/raw_profile.txt"_q));
	if (rawFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		rawFile.write(rawText.toUtf8());
	}
	QFile yamlFile(dir.filePath(u"mihomo/profile.yaml"_q));
	if (yamlFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		yamlFile.write(norm.yamlContent.toUtf8());
	}

	_nodes.clear();
	for (const auto &n : norm.nodeNames) {
		_nodes.push_back({ n, -1 });
	}
	if (_config.selectedNode.isEmpty() && !_nodes.empty()) {
		_config.selectedNode = _nodes.front().name;
	}
	saveSettings();
	appendSanitizedLog(u"Imported profile with %1 nodes"_q.arg(_nodes.size()));
	return true;
}

void MihomoManager::selectNode(
		const QString &nodeName,
		std::function<void(bool)> done) {
	_config.selectedNode = nodeName;
	saveSettings();
	if (_state != NetworkState::Connected || _loopback.controllerPort <= 0) {
		if (done) done(false);
		return;
	}
	const auto encodedGroup = QString::fromLatin1(
		QUrl::toPercentEncoding(QString::fromLatin1(kSelectorGroupName)));
	QNetworkRequest req(QUrl(u"http://127.0.0.1:%1/proxies/%2"_q
		.arg(_loopback.controllerPort)
		.arg(encodedGroup)));
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setRawHeader(
		"Authorization",
		("Bearer " + _loopback.controllerSecret).toUtf8());
	QJsonObject body;
	body.insert(u"name"_q, nodeName);
	auto *reply = _nam.put(
		req,
		QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, this, [=] {
		const auto ok = (reply->error() == QNetworkReply::NoError);
		reply->deleteLater();
		if (done) done(ok);
	});
}

void MihomoManager::testAllDelays(std::function<void()> done) {
	if (_state != NetworkState::Connected || _nodes.empty()) {
		if (done) done();
		return;
	}
	auto remaining = std::make_shared<int>(static_cast<int>(_nodes.size()));
	for (size_t i = 0; i < _nodes.size(); ++i) {
		const auto nodeName = _nodes[i].name;
		const auto encoded = QString::fromLatin1(
			QUrl::toPercentEncoding(nodeName));
		QUrlQuery q;
		q.addQueryItem(u"timeout"_q, u"5000"_q);
		q.addQueryItem(u"url"_q, QString::fromLatin1(kTelegramDelayProbeUrl));
		QNetworkRequest req(QUrl(u"http://127.0.0.1:%1/proxies/%2/delay?%3"_q
			.arg(_loopback.controllerPort)
			.arg(encoded, q.toString(QUrl::FullyEncoded))));
		req.setRawHeader(
			"Authorization",
			("Bearer " + _loopback.controllerSecret).toUtf8());
		auto *reply = _nam.get(req);
		QObject::connect(reply, &QNetworkReply::finished, this, [=] {
			const auto raw = reply->readAll();
			const auto ok = (reply->error() == QNetworkReply::NoError);
			reply->deleteLater();
			int delay = 0;
			if (ok) {
				delay = QJsonDocument::fromJson(raw)
					.object()
					.value(u"delay"_q)
					.toInt(0);
			}
			if (i < _nodes.size()) {
				_nodes[i].delayMs = delay;
			}
			if (--(*remaining) == 0 && done) {
				done();
			}
		});
	}
}

void MihomoManager::setAutoSelectBest(bool enabled) {
	_config.autoSelectBest = enabled;
	saveSettings();
}

void MihomoManager::setAutoConnect(bool enabled) {
	_config.autoConnect = enabled;
	saveSettings();
}

void MihomoManager::notifyTelegramConnecting(bool connecting) {
	if (connecting && _config.autoSelectBest && _state == NetworkState::Connected) {
		if (!_connectingWatchdog.isActive()) {
			_connectingWatchdog.start();
		}
	} else {
		_connectingWatchdog.stop();
	}
}

void MihomoManager::appendSanitizedLog(const QString &entry) {
	const auto ts = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	_logs.push_back(u"[%1] %2"_q.arg(ts, SanitizeText(entry)));
	if (_logs.size() > kMaxLogEntries) {
		_logs.removeFirst();
	}
}

void MihomoManager::scheduleReconnect() {
	++_reconnectAttempt;
	const auto delayMs = std::min(30000, 1000 * (1 << std::min(_reconnectAttempt, 4)));
	_reconnectTimer.start(delayMs);
}

void MihomoManager::attachToWindowsJobObject() {
#ifdef Q_OS_WIN
	releaseWindowsJobObject();
	HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
	if (!job) {
		return;
	}
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
	info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	::SetInformationJobObject(
		job,
		JobObjectExtendedLimitInformation,
		&info,
		sizeof(info));
	const auto pid = static_cast<DWORD>(_process.processId());
	if (pid != 0) {
		HANDLE proc = ::OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, pid);
		if (proc) {
			::AssignProcessToJobObject(job, proc);
			::CloseHandle(proc);
		}
	}
	_jobHandle = job;
#endif // Q_OS_WIN
}

void MihomoManager::releaseWindowsJobObject() {
#ifdef Q_OS_WIN
	if (_jobHandle) {
		::CloseHandle(static_cast<HANDLE>(_jobHandle));
		_jobHandle = nullptr;
	}
#endif // Q_OS_WIN
}

} // namespace BeyGram::Network
