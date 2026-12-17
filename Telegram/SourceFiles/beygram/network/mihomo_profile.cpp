/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "beygram/network/mihomo_profile.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>

namespace BeyGram::Network {
namespace {

constexpr auto kSelectorGroupName = "BeyGram Telegram";

[[nodiscard]] QString YamlQuote(QString s) {
	s.replace(QLatin1Char('\\'), u"\\\\"_q);
	s.replace(QLatin1Char('"'), u"\\\""_q);
	return QLatin1Char('"') + s + QLatin1Char('"');
}

[[nodiscard]] QString DecodeBase64IfNeeded(const QString &raw) {
	const auto trimmed = raw.trimmed();
	if (MihomoProfile::LooksLikeYaml(trimmed)
		|| MihomoProfile::LooksLikeProxyUriList(trimmed)) {
		return trimmed;
	}
	const auto decoded = QByteArray::fromBase64(trimmed.toUtf8());
	const auto decodedStr = QString::fromUtf8(decoded).trimmed();
	if (MihomoProfile::LooksLikeYaml(decodedStr)
		|| MihomoProfile::LooksLikeProxyUriList(decodedStr)) {
		return decodedStr;
	}
	return trimmed;
}

[[nodiscard]] QStringList ExtractProxyNamesFromYaml(const QString &yaml) {
	QStringList names;
	bool inProxies = false;
	const auto lines = yaml.split(QLatin1Char('\n'));
	static const QRegularExpression nameRe(u"^\\s*-\\s*\\{?\\s*name:\\s*([^,}]+)"_q);
	static const QRegularExpression subNameRe(u"^\\s+name:\\s*(.+)$"_q);
	for (const auto &line : lines) {
		const auto trimmed = line.trimmed();
		if (trimmed == u"proxies:"_q) {
			inProxies = true;
			continue;
		}
		if (inProxies && !line.isEmpty() && !line[0].isSpace() && trimmed != u"proxies:"_q) {
			inProxies = false;
		}
		if (!inProxies) {
			continue;
		}
		auto m = nameRe.match(line);
		if (!m.hasMatch()) {
			m = subNameRe.match(line);
		}
		if (m.hasMatch()) {
			auto n = m.captured(1).trimmed();
			if ((n.startsWith(QLatin1Char('"')) && n.endsWith(QLatin1Char('"')))
				|| (n.startsWith(QLatin1Char('\'')) && n.endsWith(QLatin1Char('\'')))) {
				n = n.mid(1, n.size() - 2);
			}
			if (!n.isEmpty() && !names.contains(n)) {
				names.push_back(n);
			}
		}
	}
	return names;
}

[[nodiscard]] QString ConvertUriLineToYamlProxy(
		const QString &uriLine,
		int index,
		QString &outName) {
	const auto url = QUrl(uriLine.trimmed());
	const auto scheme = url.scheme().toLower();
	auto fragment = QUrl::fromPercentEncoding(url.fragment().toUtf8()).trimmed();
	if (fragment.isEmpty()) {
		fragment = u"Node %1"_q.arg(index + 1);
	}
	outName = fragment;
	const auto host = url.host();
	const auto port = url.port(443);
	if (host.isEmpty()) {
		return QString();
	}

	if (scheme == u"vless"_q) {
		const auto q = QUrlQuery(url);
		const auto net = q.queryItemValue(u"type"_q).isEmpty()
			? u"tcp"_q
			: q.queryItemValue(u"type"_q);
		const auto sec = q.queryItemValue(u"security"_q);
		const auto sni = q.queryItemValue(u"sni"_q);
		auto block = u"  - name: %1\n    type: vless\n    server: %2\n    port: %3\n    uuid: %4\n    network: %5\n"_q
			.arg(YamlQuote(fragment), YamlQuote(host))
			.arg(port)
			.arg(YamlQuote(url.userName()), YamlQuote(net));
		if (sec == u"tls"_q || sec == u"reality"_q) {
			block += u"    tls: true\n"_q;
			if (!sni.isEmpty()) {
				block += u"    servername: %1\n"_q.arg(YamlQuote(sni));
			}
		}
		return block;
	}
	if (scheme == u"trojan"_q) {
		const auto q = QUrlQuery(url);
		const auto sni = q.queryItemValue(u"sni"_q);
		auto block = u"  - name: %1\n    type: trojan\n    server: %2\n    port: %3\n    password: %4\n"_q
			.arg(YamlQuote(fragment), YamlQuote(host))
			.arg(port)
			.arg(YamlQuote(url.userName()));
		if (!sni.isEmpty()) {
			block += u"    sni: %1\n"_q.arg(YamlQuote(sni));
		}
		return block;
	}
	if (scheme == u"hysteria2"_q || scheme == u"hy2"_q) {
		const auto q = QUrlQuery(url);
		const auto sni = q.queryItemValue(u"sni"_q);
		auto block = u"  - name: %1\n    type: hysteria2\n    server: %2\n    port: %3\n    password: %4\n"_q
			.arg(YamlQuote(fragment), YamlQuote(host))
			.arg(port)
			.arg(YamlQuote(url.userName()));
		if (!sni.isEmpty()) {
			block += u"    sni: %1\n"_q.arg(YamlQuote(sni));
		}
		return block;
	}
	if (scheme == u"vmess"_q) {
		const auto payload = QByteArray::fromBase64(
			uriLine.trimmed().mid(8).toUtf8());
		const auto obj = QJsonDocument::fromJson(payload).object();
		if (obj.isEmpty()) {
			return QString();
		}
		const auto ps = obj.value(u"ps"_q).toString(fragment);
		outName = ps;
		return u"  - name: %1\n    type: vmess\n    server: %2\n    port: %3\n    uuid: %4\n    alterId: %5\n    cipher: auto\n"_q
			.arg(
				YamlQuote(ps),
				YamlQuote(obj.value(u"add"_q).toString()),
				QString::number(obj.value(u"port"_q).toVariant().toInt()),
				YamlQuote(obj.value(u"id"_q).toString()),
				QString::number(obj.value(u"aid"_q).toVariant().toInt()));
	}
	return QString();
}

} // namespace

bool MihomoProfile::LooksLikeYaml(const QString &text) {
	return text.contains(u"proxies:"_q) || text.contains(u"proxy-groups:"_q);
}

bool MihomoProfile::LooksLikeProxyUriList(const QString &text) {
	return text.contains(u"vless://"_q)
		|| text.contains(u"vmess://"_q)
		|| text.contains(u"trojan://"_q)
		|| text.contains(u"ss://"_q)
		|| text.contains(u"hysteria2://"_q)
		|| text.contains(u"hy2://"_q);
}

NormalizedProfile MihomoProfile::Normalize(
		const QString &rawSubscription,
		const LoopbackConfig &loopback) {
	NormalizedProfile out;
	if (loopback.socksPort <= 0 || loopback.controllerPort <= 0) {
		out.error = u"Invalid loopback ports"_q;
		return out;
	}

	const auto decoded = DecodeBase64IfNeeded(rawSubscription);
	QString proxiesSection;
	QStringList nodeNames;

	if (LooksLikeYaml(decoded)) {
		nodeNames = ExtractProxyNamesFromYaml(decoded);
		// Extract the `proxies:` block from the source YAML.
		const auto lines = decoded.split(QLatin1Char('\n'));
		bool inProxies = false;
		QStringList kept;
		for (const auto &line : lines) {
			const auto trimmed = line.trimmed();
			if (trimmed == u"proxies:"_q) {
				inProxies = true;
				kept.push_back(u"proxies:"_q);
				continue;
			}
			if (inProxies) {
				if (!line.isEmpty() && !line[0].isSpace()) {
					break;
				}
				kept.push_back(line);
			}
		}
		proxiesSection = kept.join(QLatin1Char('\n'));
	} else if (LooksLikeProxyUriList(decoded)) {
		QStringList blocks;
		blocks.push_back(u"proxies:"_q);
		const auto lines = decoded.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		int idx = 0;
		for (const auto &line : lines) {
			QString name;
			const auto block = ConvertUriLineToYamlProxy(line, idx++, name);
			if (!block.isEmpty()) {
				blocks.push_back(block);
				nodeNames.push_back(name);
			}
		}
		proxiesSection = blocks.join(QLatin1Char('\n'));
	} else {
		out.error = u"Unsupported subscription or YAML format"_q;
		return out;
	}

	if (nodeNames.isEmpty()) {
		out.error = u"No valid proxy nodes found in profile"_q;
		return out;
	}

	QStringList header;
	header.push_back(u"mixed-port: 0"_q);
	header.push_back(u"socks-port: %1"_q.arg(loopback.socksPort));
	header.push_back(u"bind-address: \"127.0.0.1\""_q);
	header.push_back(u"allow-lan: false"_q);
	header.push_back(u"mode: rule"_q);
	header.push_back(u"log-level: info"_q);
	header.push_back(u"external-controller: \"127.0.0.1:%1\""_q.arg(
		loopback.controllerPort));
	header.push_back(u"secret: %1"_q.arg(YamlQuote(loopback.controllerSecret)));
	header.push_back(u"authentication:"_q);
	header.push_back(u"  - %1"_q.arg(YamlQuote(
		loopback.socksUsername + QLatin1Char(':') + loopback.socksPassword)));
	header.push_back(u"tun:\n  enable: false"_q);
	header.push_back(u"dns:\n  enable: true\n  proxy-server-nameserver:\n    - system"_q);

	QStringList groupLines;
	groupLines.push_back(u"proxy-groups:"_q);
	groupLines.push_back(u"  - name: %1"_q.arg(YamlQuote(
		QString::fromLatin1(kSelectorGroupName))));
	groupLines.push_back(u"    type: select"_q);
	groupLines.push_back(u"    proxies:"_q);
	for (const auto &name : nodeNames) {
		groupLines.push_back(u"      - %1"_q.arg(YamlQuote(name)));
	}

	QStringList rules;
	rules.push_back(u"rules:"_q);
	rules.push_back(u"  - MATCH,%1"_q.arg(
		QString::fromLatin1(kSelectorGroupName)));

	out.yamlContent = header.join(QLatin1Char('\n'))
		+ u"\n\n"_q + proxiesSection
		+ u"\n\n"_q + groupLines.join(QLatin1Char('\n'))
		+ u"\n\n"_q + rules.join(QLatin1Char('\n')) + QLatin1Char('\n');
	out.nodeNames = std::move(nodeNames);
	out.valid = true;
	return out;
}

} // namespace BeyGram::Network
