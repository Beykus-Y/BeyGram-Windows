/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>

namespace BeyGram::Network {

struct LoopbackConfig {
	int socksPort = 0;
	int controllerPort = 0;
	QString socksUsername;
	QString socksPassword;
	QString controllerSecret;
	QString selectedNode;
};

struct NormalizedProfile {
	bool valid = false;
	QString error;
	QString yamlContent;
	QStringList nodeNames;
};

class MihomoProfile final {
public:
	// Decodes raw Clash/Mihomo YAML, plain proxy URI lists (vless://, vmess://,
	// trojan://, ss://, hysteria2://), or Base64-encoded subscription bodies,
	// then normalizes to a safe loopback-only Mihomo configuration:
	// - allow-lan: false
	// - tun: { enable: false }
	// - loopback socks-port + authentication
	// - loopback external-controller + secret
	// - `BeyGram Telegram` selector group
	[[nodiscard]] static NormalizedProfile Normalize(
		const QString &rawSubscription,
		const LoopbackConfig &loopback);

	[[nodiscard]] static bool LooksLikeYaml(const QString &text);
	[[nodiscard]] static bool LooksLikeProxyUriList(const QString &text);

};

} // namespace BeyGram::Network
