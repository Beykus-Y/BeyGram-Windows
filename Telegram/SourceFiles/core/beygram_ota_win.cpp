/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include "core/beygram_ota_win.h"
#include "core/beygram_ota_archive_win.h"
#include "core/beygram_ota_contract.h"
#include "beygram_ota_config.h"

#include "config.h"
#include "platform/platform_specific.h"
#include "core/update_checker.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QStandardPaths>
#include <QtCore/QStorageInfo>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QtEndian>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <utility>
#include <windows.h>

namespace Core::BeyGramOta {
namespace {

using namespace std::chrono_literals;

constexpr auto kGitHubApi =
	"https://api.github.com/repos/Beykus-Y/BeyGram-Windows/releases?per_page=30";
constexpr auto kGitHubAssets =
	"https://github.com/Beykus-Y/BeyGram-Windows/releases/download/";
constexpr auto kExe = "BeyGram.exe";
constexpr auto kPrefix = "candidate-";
constexpr auto kSuffix = ".bgo";
constexpr auto kMagic = "BGO1";
constexpr auto kHeader = 12;
constexpr qint64 kMaxEnvelope = kMaxArchive + kMaxManifest + kMaxSignature + kHeader;

QString LaunchExecutable;
QString LaunchWorkDir;

bool NormalPrivilege() {
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
		return false;
	}
	TOKEN_ELEVATION elevation{};
	DWORD size = sizeof(elevation);
	const auto known = GetTokenInformation(token, TokenElevation, &elevation, size, &size);
	CloseHandle(token);
	return known && !elevation.TokenIsElevated;
}

QString VersionName() {
	return QString::fromLatin1(kVersion);
}

QString Channel() {
	return QString::fromLatin1(kChannel);
}

bool Eligible() {
	const auto data = QDir(psAppDataPath()).canonicalPath();
	const auto arguments = QCoreApplication::arguments();
	const auto standardLaunch = arguments.size() == 1
		|| (arguments.size() == 3 && arguments[1] == QStringLiteral("-workdir")
			&& QDir(arguments[2]).canonicalPath() == data);
	return kBuild > 0 && *kPublicKey && VersionAtLeast(VersionName(), VersionName()) && Channel() == QStringLiteral("dev") && NormalPrivilege()
		&& Core::UpdaterDisabled() && !cNoStartUpdate() && !cManyInstance()
		&& cExeName().compare(QString::fromLatin1(kExe), Qt::CaseInsensitive) == 0
		&& standardLaunch && QFileInfo(data).fileName() == QStringLiteral("BeyGram Desktop")
		&& QDir(cWorkingDir()).canonicalPath() == data;
}

QString Store() {
	if (!Eligible()) {
		return {};
	}
	auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	if (base.isEmpty() || !PlainDirectory(base)) {
		return {};
	}
	for (const auto &part : { QStringLiteral("BeyGram Desktop"), QStringLiteral("OTA-v1"), Channel() }) {
		base += '/' + part;
		if (!PlainDirectory(base) && !QDir().mkdir(base)) {
			return {};
		}
		if (!PlainDirectory(base)) {
			return {};
		}
	}
	return base;
}

struct Floor {
	qint64 build;
	QString version;
};

std::optional<Floor> ReadFloor(const QString &path) {
	if (!QFileInfo::exists(path)) {
		return Floor{ 0, VersionName() };
	}
	QFile file(path);
	if (!PlainFile(path) || !file.open(QIODevice::ReadOnly) || file.size() > 40) {
		return std::nullopt;
	}
	const auto fields = file.readAll().split('|');
	if (fields.size() != 2) {
		return std::nullopt;
	}
	const auto number = fields[0].toLongLong();
	const auto version = QString::fromLatin1(fields[1]);
	if (number <= 0 || QByteArray::number(number) != fields[0] || !VersionAtLeast(version, version)) {
		return std::nullopt;
	}
	return Floor{ number, version };
}

bool WriteFloor(const QString &path) {
	if (QFileInfo::exists(path) && !PlainFile(path)) {
		return false;
	}
	QSaveFile file(path);
	file.setDirectWriteFallback(false);
	const auto bytes = QByteArray::number(kBuild) + '|' + VersionName().toLatin1();
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

QString BuildPath(const QString &root, qint64 build) {
	return root + QString::fromLatin1(kPrefix) + QString::number(build) + QString::fromLatin1(kSuffix);
}

QList<qint64> Packages(const QString &root) {
	auto result = QList<qint64>();
	const auto files = QDir(root).entryList({QStringLiteral("candidate-*.bgo")}, QDir::Files, QDir::NoSort);
	for (const auto &name : files) {
		const auto number = name.mid(10, name.size() - 14);
		const auto build = number.toLongLong();
		if (build > 0 && number == QString::number(build) && name.size() <= 24) {
			result.push_back(build);
		}
	}
	std::sort(result.begin(), result.end(), std::greater<qint64>());
	return result;
}

bool StageLaunch(const QString &root, qint64 build, const QString &minimumVersion) {
	const auto filePath = BuildPath(root + '/', build);
	QFile file(filePath);
	if (!PlainFile(filePath) || !file.open(QIODevice::ReadOnly)
			|| file.size() < kHeader || file.size() > kMaxEnvelope) {
		return false;
	}
	const auto header = file.read(kHeader);
	if (header.size() != kHeader || !header.startsWith(kMagic)) {
		return false;
	}
	const auto manifestLength = qFromLittleEndian<quint32>(header.constData() + 4);
	const auto signatureLength = qFromLittleEndian<quint32>(header.constData() + 8);
	if (!manifestLength || manifestLength > kMaxManifest
			|| !signatureLength || signatureLength > kMaxSignature) {
		return false;
	}
	const auto manifestBytes = file.read(manifestLength);
	const auto signature = file.read(signatureLength);
	const auto tag = QStringLiteral("desktop-") + Channel() + '-' + QString::number(build);
	const auto manifest = VerifyManifest(
		manifestBytes, signature, kPublicKey, Channel(), tag, kBuild, minimumVersion);
	if (!manifest || manifestBytes.size() != manifestLength || signature.size() != signatureLength
			|| file.size() - file.pos() != manifest->size) {
		return false;
	}
	const auto data = file.read(manifest->size);
	if (!VerifyArchive(data, *manifest)) {
		return false;
	}
	const auto destination = root + QStringLiteral("/run-") + QString::number(build);
	if (!QFileInfo::exists(destination)) {
		QTemporaryDir temporary(root + QStringLiteral("/extract-XXXXXX"));
		if (!temporary.isValid() || !CheckOrExtractZip(data, temporary.path(), true)
				|| !QDir().rename(temporary.path(), destination)) {
			return false;
		}
	} else if (!CheckOrExtractZip(data, destination, false)) {
		return false;
	}
	const auto exe = destination + '/' + QString::fromLatin1(kExe);
	if (!PlainFile(exe)) {
		return false;
	}
	LaunchExecutable = exe;
	LaunchWorkDir = QDir(cWorkingDir()).canonicalPath();
	return true;
}

bool SavePackage(
		const QString &root,
		const Manifest &manifest,
		const QByteArray &manifestBytes,
		const QByteArray &signature,
		const QByteArray &data) {
	const auto path = BuildPath(root + '/', manifest.build);
	if (QFileInfo::exists(path) && !PlainFile(path)) {
		return false;
	}
	QSaveFile file(path);
	file.setDirectWriteFallback(false);
	QByteArray header(kHeader, '\0');
	std::copy_n(kMagic, 4, header.data());
	qToLittleEndian(quint32(manifestBytes.size()), header.data() + 4);
	qToLittleEndian(quint32(signature.size()), header.data() + 8);
	return file.open(QIODevice::WriteOnly)
		&& file.write(header) == header.size()
		&& file.write(manifestBytes) == manifestBytes.size()
		&& file.write(signature) == signature.size()
		&& file.write(data) == data.size()
		&& file.commit();
}

bool Allowed(const QUrl &url, bool asset, bool redirect) {
	if (!url.isValid() || url.scheme() != QStringLiteral("https")
			|| url.port(443) != 443 || !url.userInfo().isEmpty() || url.hasFragment()) {
		return false;
	}
	if (!asset) {
		return !redirect && url == QUrl(QString::fromLatin1(kGitHubApi));
	}
	const auto host = url.host();
	if (host == QStringLiteral("github.com")) {
		return url.path().startsWith(QStringLiteral("/Beykus-Y/BeyGram-Windows/releases/download/"))
			&& !url.hasQuery();
	}
	return redirect && (host == QStringLiteral("release-assets.githubusercontent.com")
		|| host == QStringLiteral("objects.githubusercontent.com")
		|| host == QStringLiteral("github-releases.githubusercontent.com"));
}

class Fetcher final : public QObject {
public:
	Fetcher(QObject *owner, QString root) : QObject(owner), _root(std::move(root)) {
	}
	void start() {
		get(QUrl(QString::fromLatin1(kGitHubApi)), 2 * 1024 * 1024, false, 0,
			[this](QByteArray data) { releases(data); });
	}

private:
	using Callback = std::function<void(QByteArray)>;

	void get(QUrl url, qint64 cap, bool asset, int redirects, Callback done) {
		if (!Allowed(url, asset, redirects != 0) || redirects > 3 || cap < 1) {
			deleteLater();
			return;
		}
		auto request = QNetworkRequest(url);
		request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
		request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
		request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
		request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
		request.setRawHeader("User-Agent", "BeyGram-Desktop-OTA/1");
		request.setRawHeader("Accept-Encoding", "identity");
		request.setRawHeader("Accept", asset ? "application/octet-stream" : "application/vnd.github+json");
		request.setTransferTimeout(30000);
		const auto reply = _network.get(request);
		reply->setReadBufferSize(256 * 1024);
		const auto data = std::make_shared<QByteArray>();
		const auto drain = [reply, data, cap] {
			const auto available = reply->bytesAvailable();
			if (available > cap - data->size()) {
				return false;
			}
			data->append(reply->readAll());
			return true;
		};
		connect(reply, &QIODevice::readyRead, this, [reply, drain] {
			if (!drain()) {
				reply->abort();
			}
		});
		QTimer::singleShot(asset ? 5min : 30s, reply, [reply] {
			if (!reply->isFinished()) {
				reply->abort();
			}
		});
		connect(reply, &QNetworkReply::finished, this, [=, this, done = std::move(done)]() mutable {
			const auto target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute);
			const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
			const auto success = reply->error() == QNetworkReply::NoError;
			reply->deleteLater();
			if (success && status >= 300 && status < 400 && target.isValid()) {
				get(url.resolved(target.toUrl()), cap, asset, redirects + 1, std::move(done));
			} else if (success && status == 200 && drain()) {
				done(std::move(*data));
			} else {
				deleteLater();
			}
		});
	}

	QUrl asset(const char *name) const {
		return QUrl(QString::fromLatin1(kGitHubAssets) + _tag + '/' + QString::fromLatin1(name));
	}

	void releases(const QByteArray &bytes) {
		for (const auto entry : QJsonDocument::fromJson(bytes).array()) {
			const auto release = entry.toObject();
			const auto tag = release.value(QStringLiteral("tag_name")).toString();
			const auto build = TagBuild(tag, Channel());
			const auto draft = release.value(QStringLiteral("draft"));
			const auto prerelease = release.value(QStringLiteral("prerelease"));
			if (draft.isBool() && !draft.toBool() && prerelease.isBool()
					&& prerelease.toBool() == (Channel() == QStringLiteral("dev"))
					&& build > kBuild && build > TagBuild(_tag, Channel())) {
				_tag = tag;
			}
		}
		if (_tag.isEmpty()) {
			deleteLater();
			return;
		}
		get(asset(kManifestName), kMaxManifest, true, 0, [this](QByteArray bytes) {
			_manifestBytes = std::move(bytes);
			get(asset(kSignatureName), kMaxSignature, true, 0, [this](QByteArray signature) {
				_manifest = VerifyManifest(
					_manifestBytes, signature, kPublicKey, Channel(), _tag, kBuild,
					QString::fromLatin1(kVersion));
				if (!_manifest) {
					deleteLater();
					return;
				}
				_signature = std::move(signature);
				const auto space = QStorageInfo(_root).bytesAvailable();
				if (space < _manifest->size + kMaxEnvelope) {
					deleteLater();
					return;
				}
				get(asset(kArchiveName), _manifest->size, true, 0, [this](QByteArray bytes) {
					if (VerifyArchive(bytes, *_manifest)) {
						(void)SavePackage(_root, *_manifest, _manifestBytes, _signature, bytes);
					}
					deleteLater();
				});
			});
		});
	}

	QNetworkAccessManager _network;
	QString _root;
	QString _tag;
	QByteArray _manifestBytes;
	QByteArray _signature;
	std::optional<Manifest> _manifest;
};

} // namespace

void StartBackgroundCheck(QObject *owner) {
	const auto root = Store();
	if (root.isEmpty()) {
		return;
	}
	const auto run = [owner, root] { (new Fetcher(owner, root))->start(); };
	QTimer::singleShot(20s, owner, run);
	const auto periodic = new QTimer(owner);
	QObject::connect(periodic, &QTimer::timeout, owner, run);
	periodic->start(6h);
}

Startup PrepareStagedLaunch() {
	const auto root = Store();
	if (root.isEmpty()) {
		return Startup::None;
	}
	const auto floorPath = root + QStringLiteral("/last-started-build");
	const auto floor = ReadFloor(floorPath);
	if (!floor) {
		return Startup::RepairRequired;
	}
	const auto minimumVersion = VersionAtLeast(floor->version, VersionName())
		? floor->version : VersionName();
	for (const auto build : Packages(root)) {
		if (build >= floor->build && build > kBuild && StageLaunch(root, build, minimumVersion)) {
			return Startup::Relaunch;
		}
	}
	if (floor->build > kBuild || !VersionAtLeast(VersionName(), floor->version)
			|| (floor->build == kBuild && floor->version != VersionName())
			|| (floor->build < kBuild && !WriteFloor(floorPath))) {
		return Startup::RepairRequired;
	}
	return Startup::None;
}

void LaunchPreparedAfterShutdown() {
	if (LaunchExecutable.isEmpty()) {
		return;
	}
	const auto executable = QDir::toNativeSeparators(LaunchExecutable).toStdWString();
	const auto directory = QDir::toNativeSeparators(QFileInfo(LaunchExecutable).absolutePath()).toStdWString();
	const auto profile = QDir::toNativeSeparators(LaunchWorkDir).toStdWString();
	auto command = L"\"" + executable + L"\" -workdir \"" + profile + L"\"";
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process{};
	if (NormalPrivilege() && CreateProcessW(
			executable.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
			nullptr, directory.c_str(), &startup, &process)) {
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
		return;
	}
	// The package or parent app may still be recoverable. Do not silently run an older
	// build against a profile that a more recent build may already have migrated.
	MessageBoxW(
		nullptr,
		L"BeyGram could not start the validated update. "
		L"Install the latest BeyGram build for this channel and try again. "
		L"Your profile was not removed.",
		L"BeyGram Desktop",
		MB_OK | MB_ICONERROR);
}

} // namespace Core::BeyGramOta
