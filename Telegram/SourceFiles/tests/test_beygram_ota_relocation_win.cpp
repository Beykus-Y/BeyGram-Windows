/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_contract.h"
#include "beygram_ota_config.h"

#include <QtCore/QFile>

using namespace Core::BeyGramOta;

namespace {

QByteArray Read(const char *path, qint64 maximum) {
	QFile file(QString::fromLocal8Bit(path));
	if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > maximum) {
		return {};
	}
	return file.readAll();
}

} // namespace

int main(int argc, char **argv) {
	if (argc != 4 || kBuild != 42 || !*kPublicKey) {
		return 1;
	}
	const auto manifest = Read(argv[1], kMaxManifest);
	const auto signature = Read(argv[2], kMaxSignature);
	const auto payload = Read(argv[3], 128);
	if (manifest.isEmpty() || signature.isEmpty() || payload.isEmpty()) {
		return 2;
	}
	const auto verify = [&](const QByteArray &sig) {
		return VerifyManifest(manifest, sig, kPublicKey, QString::fromLatin1(kChannel),
			QStringLiteral("desktop-dev-43"), kBuild, QString::fromLatin1(kVersion));
	};
	const auto checked = verify(signature);
	if (!checked || checked->build != 43 || !VerifyArchive(payload, *checked)) {
		return 3;
	}
	auto invalid = signature;
	invalid[0] = char(invalid.at(0) ^ 1);
	return verify(invalid) ? 4 : 0;
}
