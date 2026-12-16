/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_contract.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <utility>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

using namespace Core::BeyGramOta;

namespace {

using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

Key TestKey() {
	const auto context = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>(
		EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr), EVP_PKEY_CTX_free);
	EVP_PKEY *key = nullptr;
	if (!context || EVP_PKEY_keygen_init(context.get()) != 1
			|| EVP_PKEY_CTX_set_rsa_keygen_bits(context.get(), 3072) != 1
			|| EVP_PKEY_keygen(context.get(), &key) != 1) {
		EVP_PKEY_free(key);
		key = nullptr;
	}
	return Key(key, EVP_PKEY_free);
}

QByteArray ExportPublic(EVP_PKEY *key) {
	const auto bio = std::unique_ptr<BIO, decltype(&BIO_free)>(BIO_new(BIO_s_mem()), BIO_free);
	if (!bio || PEM_write_bio_PUBKEY(bio.get(), key) != 1) {
		return {};
	}
	char *text = nullptr;
	const auto size = BIO_get_mem_data(bio.get(), &text);
	return QByteArray(text, size);
}

QByteArray Sign(EVP_PKEY *key, const QByteArray &manifest) {
	const auto context = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>(
		EVP_MD_CTX_new(), EVP_MD_CTX_free);
	EVP_PKEY_CTX *keyContext = nullptr;
	size_t size = 0;
	if (!context
			|| EVP_DigestSignInit(context.get(), &keyContext, EVP_sha256(), nullptr, key) != 1
			|| EVP_PKEY_CTX_set_rsa_padding(keyContext, RSA_PKCS1_PADDING) != 1
			|| EVP_DigestSignUpdate(context.get(), manifest.constData(), size_t(manifest.size())) != 1
			|| EVP_DigestSignFinal(context.get(), nullptr, &size) != 1) {
		return {};
	}
	auto result = QByteArray(qsizetype(size), '\0');
	if (EVP_DigestSignFinal(context.get(), reinterpret_cast<unsigned char *>(result.data()), &size) != 1) {
		return {};
	}
	result.resize(qsizetype(size));
	return result;
}

} // namespace

int main() {
	auto failures = 0;
	const auto expect = [&](bool ok, const char *description) {
		if (!ok) {
			QTextStream(stderr) << description << '\n';
			++failures;
		}
	};
	expect(VersionAtLeast(QStringLiteral("0.0.10.0"), QStringLiteral("0.0.2.0")), "compare versions numerically");
	expect(!VersionAtLeast(QStringLiteral("0.0.2.0"), QStringLiteral("0.0.10.0")), "reject a product downgrade");
	expect(!VersionAtLeast(QStringLiteral("0.0.02.0"), QStringLiteral("0.0.2.0")), "reject ambiguous versions");
	const auto key = TestKey();
	const auto otherKey = TestKey();
	if (!key || !otherKey) {
		return 1;
	}
	const auto pin = ExportPublic(key.get());
	const auto payload = QByteArray("test archive bytes");
	const auto record = QJsonObject{
		{QStringLiteral("schema"), 1},
		{QStringLiteral("app"), QStringLiteral("beygram-desktop")},
		{QStringLiteral("channel"), QStringLiteral("dev")},
		{QStringLiteral("platform"), QStringLiteral("win64")},
		{QStringLiteral("build"), 42},
		{QStringLiteral("version"), QStringLiteral("0.0.2.0")},
		{QStringLiteral("tag"), QStringLiteral("desktop-dev-42")},
		{QStringLiteral("asset"), QString::fromLatin1(kArchiveName)},
		{QStringLiteral("size"), int(payload.size())},
		{QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(
			payload, QCryptographicHash::Sha256).toHex())},
	};
	const auto body = QJsonDocument(record).toJson(QJsonDocument::Compact);
	const auto signature = Sign(key.get(), body);
	const auto check = [&](const QByteArray &bytes, const QByteArray &sig, const QByteArray &pub = {}) {
		return VerifyManifest(bytes, sig, pub.isEmpty() ? pin : pub, QStringLiteral("dev"),
			QStringLiteral("desktop-dev-42"), 41, QStringLiteral("0.0.1.0"));
	};
	const auto valid = check(body, signature);
	expect(valid.has_value() && valid->build == 42 && VerifyArchive(payload, *valid), "valid signed package");
	expect(valid && !VerifyArchive(payload + '!', *valid), "reject size mismatch");
	expect(valid && !VerifyArchive(QByteArray(payload.size(), 'x'), *valid), "reject digest mismatch");
	expect(!check(body + '\n', signature), "reject changed signed bytes");
	expect(!check(body, QByteArray(signature.size(), '\0')), "reject forged signature");
	expect(!check(body, signature, ExportPublic(otherKey.get())), "reject untrusted signer");
	expect(!VerifyManifest(body, signature, pin, QStringLiteral("dev"),
		QStringLiteral("desktop-dev-42"), 42, QStringLiteral("0.0.1.0")), "reject equal build");
	const std::initializer_list<std::pair<QString, QJsonValue>> invalid = {
		{QStringLiteral("channel"), QStringLiteral("stable")},
		{QStringLiteral("platform"), QStringLiteral("win-arm64")},
		{QStringLiteral("app"), QStringLiteral("telegram-desktop")},
		{QStringLiteral("tag"), QStringLiteral("desktop-dev-0042")},
		{QStringLiteral("asset"), QStringLiteral("../../Updater.exe")},
		{QStringLiteral("version"), QStringLiteral("0.0.0.9")},
		{QStringLiteral("size"), 0},
		{QStringLiteral("build"), 40},
	};
	for (const auto &[field, value] : invalid) {
		auto changed = record;
		changed.insert(field, value);
		const auto bytes = QJsonDocument(changed).toJson(QJsonDocument::Compact);
		expect(!check(bytes, Sign(key.get(), bytes)), "reject signed but incompatible metadata");
	}
	return failures ? 1 : 0;
}
