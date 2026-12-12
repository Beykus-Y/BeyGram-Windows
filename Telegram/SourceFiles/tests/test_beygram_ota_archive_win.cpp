/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_archive_win.h"

#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTextStream>
#include <cstdio>

using namespace Core::BeyGramOta;

namespace {

const auto ValidZip = QByteArray::fromBase64(
	"UEsDBBQAAAAIAI6Fil3uQOUFCQAAAAcAAAALAAAAQmV5R3JhbS5leGVLy6woKS1KBQBQSwMEFAAA"
	"AAgAjoWKXQ8q/AANAAAACwAAABYAAABtb2R1bGVzL3g2NC93aWRnZXQuZGxsS8nJ0U3LrCgpLUoF"
	"AFBLAQIUAxQAAAAIAI6Fil3uQOUFCQAAAAcAAAALAAAAAAAAAAAAAACAAQAAAABCZXlHcmFtLmV4"
	"ZVBLAQIUAxQAAAAIAI6Fil0PKvwADQAAAAsAAAAWAAAAAAAAAAAAAACAATIAAABtb2R1bGVzL3g2"
	"NC93aWRnZXQuZGxsUEsFBgAAAAACAAIAfQAAAHMAAAAAAA==");

const auto NoExeZip = QByteArray::fromBase64(
	"UEsDBBQAAAAIAI6Fil0Mfn/YBgAAAAQAAAAHAAAATElDRU5TRStJLS4BAFBLAQIUAxQAAAAIAI6F"
	"il0Mfn/YBgAAAAQAAAAHAAAAAAAAAAAAAACAAQAAAABMSUNFTlNFUEsFBgAAAAABAAEANQAAACsA"
	"AAAAAA==");

const auto ProfileZip = QByteArray::fromBase64(
	"UEsDBBQAAAAIAI6Fil3uQOUFCQAAAAcAAAALAAAAQmV5R3JhbS5leGVLy6woKS1KBQBQSwMEFAAA"
	"AAgAjoWKXTYQNtEMAAAACgAAAA0AAAB0ZGF0YS9leGFtcGxly8vXLSjKT8vMSQUAUEsBAhQDFAAA"
	"AAgAjoWKXe5A5QUJAAAABwAAAAsAAAAAAAAAAAAAAIABAAAAAEJleUdyYW0uZXhlUEsBAhQDFAAA"
	"AAgAjoWKXTYQNtEMAAAACgAAAA0AAAAAAAAAAAAAAIABMgAAAHRkYXRhL2V4YW1wbGVQSwUGAAAA"
	"AAIAAgB0AAAAaQAAAAAA");

} // namespace

int main() {
	auto failures = 0;
	const auto expect = [&](bool ok, const char *description) {
		if (!ok) {
			QTextStream(stderr) << description << '\n';
			++failures;
		}
	};
	QTemporaryDir good;
	expect(good.isValid() && CheckOrExtractZip(ValidZip, good.path(), true), "extract valid fixture");
	expect(CheckOrExtractZip(ValidZip, good.path(), false), "validate exact staged files");
	QFile extra(good.filePath(QStringLiteral("unexpected.dll")));
	expect(extra.open(QIODevice::WriteOnly), "prepare extra-file fixture");
	extra.close();
	expect(!CheckOrExtractZip(ValidZip, good.path(), false), "reject extra staged file");
	expect(extra.remove(), "clean fixture");
	QFile changed(good.filePath(QStringLiteral("BeyGram.exe")));
	expect(changed.open(QIODevice::WriteOnly | QIODevice::Truncate), "prepare altered fixture");
	changed.write("changed");
	changed.close();
	expect(!CheckOrExtractZip(ValidZip, good.path(), false), "reject staged binary with changed bytes");
	QTemporaryDir missing;
	expect(missing.isValid() && !CheckOrExtractZip(NoExeZip, missing.path(), true), "reject package without BeyGram.exe");
	QTemporaryDir profile;
	expect(profile.isValid() && !CheckOrExtractZip(ProfileZip, profile.path(), true), "reject profile contents");
	expect(!QFileInfo::exists(profile.filePath(QStringLiteral("tdata"))), "profile folder never created");
	expect(!CheckOrExtractZip(ValidZip.first(40), profile.path(), true), "reject incomplete archive");
	return failures ? 1 : 0;
}
