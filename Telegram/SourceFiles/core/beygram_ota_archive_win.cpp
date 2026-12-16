/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_archive_win.h"
#include "core/beygram_ota_contract.h"

#include <QtCore/QBuffer>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QStorageInfo>
#include <array>
#include <minizip/unzip.h>
#include <windows.h>

namespace Core::BeyGramOta {
namespace {

constexpr auto kMaxEntries = 4096;
constexpr qint64 kMaxExpanded = 768 * 1024 * 1024;

bool PlainPath(const QString &path, bool directory) {
	const auto attributes = GetFileAttributesW(
		reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()));
	return attributes != INVALID_FILE_ATTRIBUTES
		&& !(attributes & FILE_ATTRIBUTE_REPARSE_POINT)
		&& bool(attributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

bool SafePath(const QString &path) {
	static const auto component = QRegularExpression(
		QStringLiteral("\\A[A-Za-z0-9_][A-Za-z0-9_. -]{0,89}\\z"));
	static const auto reserved = QRegularExpression(
		QStringLiteral("\\A(?:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])\\z"),
		QRegularExpression::CaseInsensitiveOption);
	static const auto blocked = QSet<QString>{
		QStringLiteral("tdata"), QStringLiteral("tupdates"),
		QStringLiteral("telegramforceportable"), QStringLiteral("beygramforceportable"),
		QStringLiteral("telegram.exe"), QStringLiteral("updater.exe"),
	};
	if (path.isEmpty() || path.size() > 200) {
		return false;
	}
	for (const auto &part : path.split('/')) {
		if (!component.match(part).hasMatch() || part.endsWith('.') || part.endsWith(' ')
				|| reserved.match(part.section('.', 0, 0).trimmed()).hasMatch()
				|| blocked.contains(part.toLower())) {
			return false;
		}
	}
	return true;
}

voidpf ZCALLBACK Open(voidpf opaque, const void *, int mode) {
	const auto input = static_cast<QBuffer *>(opaque);
	return ((mode & ZLIB_FILEFUNC_MODE_READ) && input->seek(0)) ? opaque : nullptr;
}

uLong ZCALLBACK Read(voidpf, voidpf stream, void *target, uLong size) {
	const auto result = static_cast<QBuffer *>(stream)->read(static_cast<char *>(target), size);
	return result < 0 ? 0 : uLong(result);
}

uLong ZCALLBACK Write(voidpf, voidpf, const void *, uLong) {
	return 0;
}

ZPOS64_T ZCALLBACK Tell(voidpf, voidpf stream) {
	return ZPOS64_T(static_cast<QBuffer *>(stream)->pos());
}

long ZCALLBACK Seek(voidpf, voidpf stream, ZPOS64_T offset, int mode) {
	const auto input = static_cast<QBuffer *>(stream);
	if (offset > ZPOS64_T(input->size())) {
		return -1;
	}
	const auto base = (mode == ZLIB_FILEFUNC_SEEK_SET)
		? qint64(0)
		: (mode == ZLIB_FILEFUNC_SEEK_CUR)
		? input->pos()
		: (mode == ZLIB_FILEFUNC_SEEK_END)
		? input->size()
		: -1;
	return base >= 0 && qint64(offset) <= input->size() - base
		&& input->seek(base + qint64(offset)) ? 0 : -1;
}

int ZCALLBACK NoOp(voidpf, voidpf) {
	return 0;
}

bool PrepareDirectory(const QString &root, const QString &path, bool extract) {
	auto prefix = root;
	for (const auto &part : path.split('/', Qt::SkipEmptyParts)) {
		prefix += '/' + part;
		if (extract && !PlainDirectory(prefix) && !QDir().mkdir(prefix)) {
			return false;
		}
		if (!PlainDirectory(prefix)) {
			return false;
		}
	}
	return true;
}

} // namespace

bool PlainFile(const QString &path) {
	return PlainPath(path, false);
}

bool PlainDirectory(const QString &path) {
	return PlainPath(path, true);
}

bool CheckOrExtractZip(
		const QByteArray &verifiedZip,
		const QString &destination,
		bool extract) {
	if (!PlainDirectory(destination)) {
		return false;
	}
	QBuffer input;
	input.setData(verifiedZip);
	if (!input.open(QIODevice::ReadOnly)) {
		return false;
	}
	zlib_filefunc64_def callbacks = { Open, Read, Write, Tell, Seek, NoOp, NoOp, &input };
	auto archive = unzOpen2_64("verified-package", &callbacks);
	if (!archive) {
		return false;
	}
	const auto check = [&] {
		unz_global_info64 metadata{};
		if (unzGetGlobalInfo64(archive, &metadata) != UNZ_OK
				|| !metadata.number_entry || metadata.number_entry > kMaxEntries
				|| unzGoToFirstFile(archive) != UNZ_OK) {
			return false;
		}
		if (extract && QStorageInfo(destination).bytesAvailable() < kMaxExpanded) {
			return false;
		}
		QSet<QString> entries;
		QSet<QString> expectedFiles;
		QSet<QString> expectedFolders;
		qint64 expanded = 0;
		std::array<char, 128 * 1024> buffer;
		for (decltype(metadata.number_entry) i = 0; i != metadata.number_entry; ++i) {
			char name[256] = {};
			unz_file_info64 info{};
			if (unzGetCurrentFileInfo64(archive, &info, name, sizeof(name), nullptr, 0, nullptr, 0) != UNZ_OK
					|| !info.size_filename || info.size_filename >= sizeof(name)
					|| info.uncompressed_size > ZPOS64_T(kMaxArchive)
					|| (info.flag & 1)) {
				return false;
			}
			const auto raw = QByteArray(name, qsizetype(info.size_filename));
			if (raw.contains('\0')) {
				return false;
			}
			const auto isFolder = raw.endsWith('/');
			const auto relative = QString::fromLatin1(isFolder ? raw.chopped(1) : raw);
			const auto key = relative.toLower();
			const auto unixType = (info.external_fa >> 16) & 0170000;
			const auto full = destination + '/' + relative;
			if (!SafePath(relative) || full.size() > 245 || entries.contains(key)
					|| (unixType && unixType != (isFolder ? 0040000 : 0100000))
					|| (info.external_fa & FILE_ATTRIBUTE_REPARSE_POINT)
					|| (isFolder && info.uncompressed_size)) {
				return false;
			}
			entries.insert(key);
			auto folder = isFolder ? relative : relative.section('/', 0, -2);
			if (!relative.contains('/') && !isFolder) {
				folder.clear();
			}
			if (!PrepareDirectory(destination, folder, extract)) {
				return false;
			}
			auto parts = folder.split('/', Qt::SkipEmptyParts);
			while (!parts.isEmpty()) {
				expectedFolders.insert(parts.join('/').toLower());
				parts.removeLast();
			}
			if (!isFolder) {
				expectedFiles.insert(key);
				expanded += qint64(info.uncompressed_size);
				if (expanded > kMaxExpanded
						|| (!extract && (!PlainFile(full) || QFileInfo(full).size() != qint64(info.uncompressed_size)))
						|| unzOpenCurrentFile(archive) != UNZ_OK) {
					return false;
				}
				QFile file(full);
				const auto mode = extract ? (QIODevice::WriteOnly | QIODevice::NewOnly) : QIODevice::ReadOnly;
				auto valid = file.open(mode);
				qint64 total = 0;
				while (valid) {
					const auto read = unzReadCurrentFile(archive, buffer.data(), unsigned(buffer.size()));
					if (read <= 0) {
						valid = (read == 0);
						break;
					}
					total += read;
					valid = total <= qint64(info.uncompressed_size)
						&& (extract
							? file.write(buffer.data(), read) == read
							: file.read(read) == QByteArray::fromRawData(buffer.data(), read));
				}
				const auto closeResult = unzCloseCurrentFile(archive);
				if (!valid || total != qint64(info.uncompressed_size)
						|| (extract && !file.flush()) || closeResult != UNZ_OK) {
					return false;
				}
			}
			if ((i + 1 < metadata.number_entry) && unzGoToNextFile(archive) != UNZ_OK) {
				return false;
			}
		}
		if (!expectedFiles.contains(QStringLiteral("beygram.exe"))) {
			return false;
		}
		QDirIterator actual(
			destination,
			QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
			QDirIterator::Subdirectories);
		const auto root = QDir(destination);
		int actualCount = 0;
		while (actual.hasNext()) {
			const auto full = actual.next();
			const auto key = root.relativeFilePath(full).toLower();
			++actualCount;
			if (!(PlainFile(full) && expectedFiles.contains(key))
					&& !(PlainDirectory(full) && expectedFolders.contains(key))) {
				return false;
			}
		}
		return actualCount == expectedFiles.size() + expectedFolders.size();
	};
	const auto ok = check();
	unzClose(archive);
	return ok;
}

} // namespace Core::BeyGramOta
