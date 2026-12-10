/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_contract.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <array>
#include <memory>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

namespace Core::BeyGramOta {
namespace {

std::optional<std::array<unsigned, 4>> Version(const QString &text) {
	static const auto pattern = QRegularExpression(
		QStringLiteral("\\A(0|[1-9][0-9]{0,5})(?:\\.(0|[1-9][0-9]{0,5})){3}\\z"));
	if (!pattern.match(text).hasMatch()) {
		return std::nullopt;
	}
	const auto values = text.split('.');
	return std::array<unsigned, 4>{
		values[0].toUInt(), values[1].toUInt(), values[2].toUInt(), values[3].toUInt(),
	};
}

bool VerifySignature(
		const QByteArray &bytes,
		const QByteArray &signature,
		const QByteArray &publicKey) {
	if (publicKey.isEmpty() || publicKey.size() > 4096
			|| bytes.isEmpty() || bytes.size() > kMaxManifest
			|| signature.isEmpty() || signature.size() > kMaxSignature) {
		return false;
	}
	const auto bio = std::unique_ptr<BIO, decltype(&BIO_free)>(
		BIO_new_mem_buf(publicKey.constData(), int(publicKey.size())), BIO_free);
	const auto key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>(
		bio ? PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr) : nullptr,
		EVP_PKEY_free);
	const auto context = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>(
		EVP_MD_CTX_new(), EVP_MD_CTX_free);
	EVP_PKEY_CTX *keyContext = nullptr;
	return key && context
		&& EVP_PKEY_base_id(key.get()) == EVP_PKEY_RSA
		&& EVP_PKEY_bits(key.get()) >= 3072
		&& EVP_PKEY_size(key.get()) == signature.size()
		&& EVP_DigestVerifyInit(context.get(), &keyContext, EVP_sha256(), nullptr, key.get()) == 1
		&& EVP_PKEY_CTX_set_rsa_padding(keyContext, RSA_PKCS1_PADDING) == 1
		&& EVP_DigestVerifyUpdate(context.get(), bytes.constData(), size_t(bytes.size())) == 1
		&& EVP_DigestVerifyFinal(
			context.get(),
			reinterpret_cast<const unsigned char *>(signature.constData()),
			size_t(signature.size())) == 1;
}

} // namespace

bool VersionAtLeast(const QString &version, const QString &minimum) {
	const auto candidate = Version(version);
	const auto floor = Version(minimum);
	return candidate && floor && *candidate >= *floor;
}

bool IsChannel(const QString &channel) {
	return channel == QStringLiteral("dev") || channel == QStringLiteral("stable");
}

qint64 TagBuild(const QString &tag, const QString &channel) {
	if (!IsChannel(channel)) {
		return 0;
	}
	const auto prefix = QStringLiteral("desktop-") + channel + '-';
	if (!tag.startsWith(prefix)) {
		return 0;
	}
	const auto suffix = tag.mid(prefix.size());
	static const auto pattern = QRegularExpression(QStringLiteral("\\A[1-9][0-9]{0,9}\\z"));
	return pattern.match(suffix).hasMatch() ? suffix.toLongLong() : 0;
}

std::optional<Manifest> VerifyManifest(
		const QByteArray &bytes,
		const QByteArray &signature,
		const QByteArray &publicKey,
		const QString &channel,
		const QString &expectedTag,
		qint64 installedBuild,
		const QString &installedVersion) {
	if (installedBuild < 1 || !IsChannel(channel)
			|| !VerifySignature(bytes, signature, publicKey)) {
		return std::nullopt;
	}
	const auto json = QJsonDocument::fromJson(bytes).object();
	const auto tag = json.value(QStringLiteral("tag")).toString();
	const auto build = json.value(QStringLiteral("build")).toInteger();
	const auto size = json.value(QStringLiteral("size")).toInteger();
	const auto version = json.value(QStringLiteral("version")).toString();
	const auto hash = json.value(QStringLiteral("sha256")).toString();
	static const auto hashPattern = QRegularExpression(QStringLiteral("\\A[0-9a-f]{64}\\z"));
	if (json.size() != 10
			|| json.value(QStringLiteral("schema")).toInteger() != 1
			|| json.value(QStringLiteral("app")).toString() != QStringLiteral("beygram-desktop")
			|| json.value(QStringLiteral("channel")).toString() != channel
			|| json.value(QStringLiteral("platform")).toString() != QStringLiteral("win64")
			|| json.value(QStringLiteral("asset")).toString() != QString::fromLatin1(kArchiveName)
			|| (!expectedTag.isEmpty() && tag != expectedTag)
			|| build <= installedBuild || TagBuild(tag, channel) != build
			|| !VersionAtLeast(version, installedVersion)
			|| size < 1 || size > kMaxArchive
			|| !hashPattern.match(hash).hasMatch()) {
		return std::nullopt;
	}
	return Manifest{ tag, version, build, size, QByteArray::fromHex(hash.toLatin1()) };
}

bool VerifyArchive(const QByteArray &archive, const Manifest &manifest) {
	return archive.size() == manifest.size
		&& QCryptographicHash::hash(archive, QCryptographicHash::Sha256) == manifest.sha256;
}

} // namespace Core::BeyGramOta
