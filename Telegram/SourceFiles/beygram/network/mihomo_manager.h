/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "beygram/network/mihomo_profile.h"
#include "mtproto/mtproto_proxy_data.h"

#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>

#include <functional>
#include <vector>

namespace BeyGram::Network {

enum class NetworkState {
	Disconnected,
	Connecting,
	Connected,
	Error,
};

struct ProxyNodeStatus {
	QString name;
	int delayMs = -1; // -1 = untested, 0 = timeout/unreachable
};

struct MihomoConfigState {
	QString subscriptionUrl;
	QString selectedNode;
	bool autoConnect = false;
	bool autoSelectBest = false;
	QString coreVersion;
};

class MihomoManager final : public QObject {
public:
	static MihomoManager &Instance();

	explicit MihomoManager(QObject *parent = nullptr);
	~MihomoManager() override;

	void setDataDir(const QString &tdataDir);
	void loadSettings();
	void saveSettings() const;

	// Core binary path (`<tdata>/mihomo/mihomo.exe`) & safe SHA-256 verification.
	[[nodiscard]] QString coreBinaryPath() const;
	[[nodiscard]] bool isCorePresent() const;
	[[nodiscard]] static bool VerifyFileSha256(
		const QString &filePath,
		const QString &expectedHexSha256);

	// Lifecycle (never alters Windows system proxy or TUN).
	bool start(QString *outError = nullptr);
	void stop();
	void restart();

	[[nodiscard]] NetworkState state() const { return _state; }
	[[nodiscard]] const LoopbackConfig &loopback() const { return _loopback; }
	[[nodiscard]] const MihomoConfigState &config() const { return _config; }
	[[nodiscard]] const std::vector<ProxyNodeStatus> &nodes() const { return _nodes; }
	[[nodiscard]] QStringList sanitizedLogs() const { return _logs; }

	// Subscription & Profile
	void importSubscriptionUrl(
		const QString &url,
		std::function<void(bool ok, QString message)> done);
	bool importRawProfile(const QString &rawText, QString *outError = nullptr);

	// Node selection & Delay checks (`https://web.telegram.org/`)
	void selectNode(
		const QString &nodeName,
		std::function<void(bool ok)> done = nullptr);
	void testAllDelays(std::function<void()> done = nullptr);
	void setAutoSelectBest(bool enabled);
	void setAutoConnect(bool enabled);

	// Called when Telegram MTProto remains in Connecting state > 8s.
	void notifyTelegramConnecting(bool connecting);

private:
	void ensureLoopbackCredentials();
	[[nodiscard]] static int FindFreeLoopbackPort();
	void appendSanitizedLog(const QString &entry);
	void attachToWindowsJobObject();
	void releaseWindowsJobObject();
	void scheduleReconnect();
	void applyLoopbackProxyToTelegram();
	void restorePreviousTelegramProxy();

	bool _telegramProxyApplied = false;
	MTP::ProxyData _previousProxy;
	MTP::ProxyData::Settings _previousProxySettings = MTP::ProxyData::Settings::System;

	QString _tdataDir;
	QProcess _process;
	QNetworkAccessManager _nam;
	QTimer _reconnectTimer;
	QTimer _connectingWatchdog;
	NetworkState _state = NetworkState::Disconnected;
	LoopbackConfig _loopback;
	MihomoConfigState _config;
	QString _hwid;
	std::vector<ProxyNodeStatus> _nodes;
	QStringList _logs;
	int _reconnectAttempt = 0;
	bool _manualStop = false;

#ifdef Q_OS_WIN
	void *_jobHandle = nullptr;
#endif // Q_OS_WIN

};

} // namespace BeyGram::Network
