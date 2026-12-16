/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "core/launcher.h"

#include "platform/platform_launcher.h"
#include "platform/platform_specific.h"
#include "base/options.h"
#include "base/platform/base_platform_info.h"
#include "base/platform/base_platform_file_utilities.h"
#include "ui/main_queue_processor.h"
#include "core/crash_reports.h"
#include "core/update_checker.h"
#ifdef BEYGRAM_DESKTOP_OTA_AVAILABLE
#include "core/beygram_ota_win.h"
#endif
#include "core/sandbox.h"
#include "core/version.h"
#include "base/concurrent_timer.h"

#include <QtCore/QFileInfo>
#include <QtCore/QLoggingCategory>
#include <QtCore/QStandardPaths>
#include <QtCore/QLibraryInfo>

extern "C" {
#include <libavutil/log.h>
} // extern "C"

namespace Core {
namespace {

uint64 InstallationTag = 0;

base::options::toggle OptionHighDpiDownscale({
	.id = kOptionHighDpiDownscale,
	.name = "High DPI downscale",
	.description = "Follow system interface scale settings exactly"
		" (another approach, likely better quality).",
	.scope = [] {
		return !Platform::IsMac()
			&& QLibraryInfo::version() >= QVersionNumber(6, 8);
	},
	.restartRequired = true,
});

base::options::toggle OptionFreeType({
	.id = kOptionFreeType,
	.name = "FreeType font engine",
	.description = "Use the font engine from Linux instead of the system one.",
	.scope = base::options::windows | base::options::macos,
	.restartRequired = true,
});

class FilteredCommandLineArguments {
public:
	FilteredCommandLineArguments(int argc, char **argv);

	int &count();
	char **values();

private:
	static constexpr auto kForwardArgumentCount = 1;

	int _count = 0;
	std::vector<QByteArray> _owned;
	std::vector<char*> _arguments;

	void pushArgument(const char *text);

};

FilteredCommandLineArguments::FilteredCommandLineArguments(
	int argc,
	char **argv) {
	// For now just pass only the first argument, the executable path.
	for (auto i = 0; i != kForwardArgumentCount; ++i) {
		pushArgument(argv[i]);
	}

#if defined Q_OS_WIN || defined Q_OS_MACOS
	if (OptionFreeType.value() || OptionHighDpiDownscale.value()) {
		pushArgument("-platform");
#ifdef Q_OS_WIN
		pushArgument("windows:fontengine=freetype");
#else // Q_OS_WIN
		pushArgument("cocoa:fontengine=freetype");
#endif // !Q_OS_WIN
	}
#endif // Q_OS_WIN || Q_OS_MACOS

	pushArgument(nullptr);
}

int &FilteredCommandLineArguments::count() {
	_count = _arguments.size() - 1;
	return _count;
}

char **FilteredCommandLineArguments::values() {
	return _arguments.data();
}

void FilteredCommandLineArguments::pushArgument(const char *text) {
	_owned.emplace_back(text);
	_arguments.push_back(_owned.back().data());
}

QString DebugModeSettingPath() {
	return cWorkingDir() + u"tdata/withdebug"_q;
}

void WriteDebugModeSetting() {
	auto file = QFile(DebugModeSettingPath());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(Logs::DebugEnabled() ? "1" : "0");
	}
}

void ComputeDebugMode() {
	Logs::SetDebugEnabled(cAlphaVersion() != 0);
	const auto debugModeSettingPath = DebugModeSettingPath();
	auto file = QFile(debugModeSettingPath);
	if (file.exists() && file.open(QIODevice::ReadOnly)) {
		Logs::SetDebugEnabled(file.read(1) != "0");
#if defined _DEBUG && !defined Q_OS_MACOS
	} else {
		Logs::SetDebugEnabled(true);
#endif
	}
	if (cDebugMode()) {
		Logs::SetDebugEnabled(true);
	}
	if (Logs::DebugEnabled()) {
		QLoggingCategory::setFilterRules("qt.qpa.gl.debug=true");
	}
}

void ComputeExternalUpdater() {
	auto locations = QStandardPaths::standardLocations(
		QStandardPaths::AppDataLocation);
	if (locations.isEmpty()) {
		locations << QString();
	}
	locations[0] = QDir::cleanPath(cWorkingDir());
	locations << QDir::cleanPath(cExeDir());
	for (const auto &location : locations) {
		const auto dir = location + u"/externalupdater.d"_q;
		for (const auto &info : QDir(dir).entryInfoList(QDir::Files)) {
			QFile file(info.absoluteFilePath());
			if (file.open(QIODevice::ReadOnly)) {
				QTextStream fileStream(&file);
				while (!fileStream.atEnd()) {
					const auto path = fileStream.readLine();
					if (path == (cExeDir() + cExeName())) {
						SetUpdaterDisabledAtStartup();
						return;
					}
				}
			}
		}
	}
}

QString InstallBetaVersionsSettingPath() {
	return cWorkingDir() + u"tdata/devversion"_q;
}

void WriteInstallBetaVersionsSetting() {
	QFile f(InstallBetaVersionsSettingPath());
	if (f.open(QIODevice::WriteOnly)) {
		f.write(cInstallBetaVersion() ? "1" : "0");
	}
}

void ComputeInstallBetaVersions() {
	const auto installBetaSettingPath = InstallBetaVersionsSettingPath();
	if (cAlphaVersion()) {
		cSetInstallBetaVersion(false);
	} else if (QFile::exists(installBetaSettingPath)) {
		QFile f(installBetaSettingPath);
		if (f.open(QIODevice::ReadOnly)) {
			cSetInstallBetaVersion(f.read(1) != "0");
		}
	} else if (AppBetaVersion) {
		WriteInstallBetaVersionsSetting();
	}
}

void ComputeInstallationTag() {
	InstallationTag = 0;
	auto file = QFile(cWorkingDir() + u"tdata/usertag"_q);
	if (file.open(QIODevice::ReadOnly)) {
		const auto result = file.read(
			reinterpret_cast<char*>(&InstallationTag),
			sizeof(uint64));
		if (result != sizeof(uint64)) {
			InstallationTag = 0;
		}
		file.close();
	}
	if (!InstallationTag) {
		auto generator = std::mt19937(std::random_device()());
		auto distribution = std::uniform_int_distribution<uint64>();
		do {
			InstallationTag = distribution(generator);
		} while (!InstallationTag);

		if (file.open(QIODevice::WriteOnly)) {
			file.write(
				reinterpret_cast<char*>(&InstallationTag),
				sizeof(uint64));
			file.close();
		}
	}
}

#ifdef Q_OS_WIN

bool HasProfileRedirect(const QString &path) {
	for (auto current = QDir::cleanPath(path); !current.isEmpty();) {
		const auto info = QFileInfo(current);
		if (info.isSymLink() || info.isJunction()) {
			return true;
		}
		const auto parent = info.absolutePath();
		if (parent == current) {
			break;
		}
		current = parent;
	}
	return false;
}

bool HasTelegramProfileConflict(const QDir &root) {
	for (const auto &name : { u"Telegram.exe"_q, u"TelegramForcePortable"_q,
			u"TelegramAlpha_data"_q, u"TelegramBeta_data"_q }) {
		const auto conflicting = root.filePath(name);
		if (QFileInfo::exists(conflicting) || HasProfileRedirect(conflicting)) {
			return true;
		}
	}
	return false;
}

bool RecognizedLegacyBeyGramProfile(const QDir &root) {
	// The operator must explicitly select an isolated old BeyGram profile.
	const auto tagPath = root.filePath(u"tdata/usertag"_q);
	const auto tag = QFileInfo(tagPath);
	const auto logPath = root.filePath(u"log.txt"_q);
	if (HasProfileRedirect(tagPath) || HasProfileRedirect(logPath)
		|| !tag.isFile() || tag.size() != sizeof(uint64)
		|| !QFileInfo(logPath).isFile()) {
		return false;
	}
	auto log = QFile(logPath);
	if (!log.open(QIODevice::ReadOnly)) {
		return false;
	}
	const auto text = QString::fromUtf8(log.read(64 * 1024));
	const auto canonical = QFileInfo(root.path()).canonicalFilePath();
	if (canonical.isEmpty()) {
		return false;
	}
	auto branded = false;
	auto sameFolder = false;
	for (const auto &line : text.split(u'\n')) {
		const auto message = line.indexOf(u"] "_q);
		if (message < 0) {
			continue;
		}
		const auto payload = line.mid(message + 2).trimmed();
		const auto workDirPrefix = u"Working dir: "_q;
		if (payload.startsWith(u"BeyGram Desktop: "_q)
			&& payload.contains(u", Telegram Desktop base: "_q)) {
			branded = true;
		} else if (payload.startsWith(workDirPrefix)
			&& QDir::cleanPath(payload.mid(workDirPrefix.size())).compare(
				QDir::cleanPath(canonical), Qt::CaseInsensitive) == 0) {
			sameFolder = true;
		}
	}
	return branded && sameFolder;
}

bool OpenBeyGramProfile(
		const QString &path,
		bool standardProfile,
		bool adoptLegacy) {
	if (path.isEmpty() || !QDir::isAbsolutePath(path)
		|| HasProfileRedirect(path)) {
		return false;
	}
	const auto root = QDir(path);
	// Even a marked or standard directory can become shared later.
	if (HasTelegramProfileConflict(root)) {
		return false;
	}
	const auto tdata = root.filePath(u"tdata"_q);
	const auto tdataInfo = QFileInfo(tdata);
	if (HasProfileRedirect(tdata) || (tdataInfo.exists() && !tdataInfo.isDir())) {
		return false;
	}
	const auto markerPath = root.filePath(u".beygram-profile"_q);
	if (HasProfileRedirect(markerPath)) {
		return false;
	}
	const auto markerContents = QByteArray("BeyGram Desktop profile v1\n");
	const auto ownsProfile = [&] {
		const auto info = QFileInfo(markerPath);
		if (!info.isFile() || info.size() != markerContents.size()
			|| HasProfileRedirect(markerPath)) {
			return false;
		}
		auto marker = QFile(markerPath);
		return marker.open(QIODevice::ReadOnly)
			&& marker.read(markerContents.size()) == markerContents;
	};

	// Only the dedicated AppData profile can predate our marker. An
	// unmarked non-empty custom directory can belong to another client.
	if (QFileInfo::exists(markerPath)) {
		return ownsProfile();
	}
	if ((!standardProfile && root.exists() && !root.isEmpty(
			QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)
			&& (!adoptLegacy || !RecognizedLegacyBeyGramProfile(root)))
		|| !QDir().mkpath(path)) {
		return false;
	}
	auto marker = QFile(markerPath);
	if (!marker.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
		return ownsProfile();
	}
	const auto written = marker.write(markerContents);
	return written == markerContents.size() && marker.flush();
}

#else // Q_OS_WIN

bool MoveLegacyAlphaFolder(const QString &folder, const QString &file) {
	const auto was = cExeDir() + folder;
	const auto now = cExeDir() + u"TelegramForcePortable"_q;
	if (QDir(was).exists() && !QDir(now).exists()) {
		const auto oldFile = was + "/tdata/" + file;
		const auto newFile = was + "/tdata/alpha";
		if (QFile::exists(oldFile) && !QFile::exists(newFile)) {
			if (!QFile(oldFile).copy(newFile)) {
				LOG(("FATAL: Could not copy '%1' to '%2'").arg(
					oldFile,
					newFile));
				return false;
			}
		}
		if (!QDir().rename(was, now)) {
			LOG(("FATAL: Could not rename '%1' to '%2'").arg(was, now));
			return false;
		}
	}
	return true;
}

bool MoveLegacyAlphaFolder() {
	if (!MoveLegacyAlphaFolder(u"TelegramAlpha_data"_q, u"alpha"_q)
		|| !MoveLegacyAlphaFolder(u"TelegramBeta_data"_q, u"beta"_q)) {
		return false;
	}
	return true;
}

bool CheckPortableVersionFolder() {
	if (!MoveLegacyAlphaFolder()) {
		return false;
	}

	const auto portable = cExeDir() + u"TelegramForcePortable"_q;
	QFile key(portable + u"/tdata/alpha"_q);
	if (cAlphaVersion()) {
		Assert(*AlphaPrivateKey != 0);

		cForceWorkingDir(portable);
		QDir().mkpath(cWorkingDir() + u"tdata"_q);
		cSetAlphaPrivateKey(QByteArray(AlphaPrivateKey));
		if (!key.open(QIODevice::WriteOnly)) {
			LOG(("FATAL: Could not open '%1' for writing private key!"
				).arg(key.fileName()));
			return false;
		}
		QDataStream dataStream(&key);
		dataStream.setVersion(QDataStream::Qt_5_3);
		dataStream << quint64(cRealAlphaVersion()) << cAlphaPrivateKey();
		return true;
	}
	if (!QDir(portable).exists()) {
		return true;
	}
	cForceWorkingDir(portable);
	if (!key.exists()) {
		return true;
	}

	if (!key.open(QIODevice::ReadOnly)) {
		LOG(("FATAL: could not open '%1' for reading private key. "
			"Delete it or reinstall private alpha version."
			).arg(key.fileName()));
		return false;
	}
	QDataStream dataStream(&key);
	dataStream.setVersion(QDataStream::Qt_5_3);

	quint64 v;
	QByteArray k;
	dataStream >> v >> k;
	if (dataStream.status() != QDataStream::Ok || k.isEmpty()) {
		LOG(("FATAL: '%1' is corrupted. "
			"Delete it or reinstall private alpha version."
			).arg(key.fileName()));
		return false;
	}
	cSetAlphaVersion(AppVersion * 1000ULL);
	cSetAlphaPrivateKey(k);
	cSetRealAlphaVersion(v);
	return true;
}

#endif // Q_OS_WIN

base::options::toggle OptionFractionalScalingEnabled({
	.id = kOptionFractionalScalingEnabled,
	.name = "Enable precise High DPI scaling",
	.description = "Follow system interface scale settings exactly.",
	.scope = base::options::windows | base::options::linux,
	.restartRequired = true,
});

} // namespace

const char kOptionFractionalScalingEnabled[] = "fractional-scaling-enabled";
const char kOptionHighDpiDownscale[] = "high-dpi-downscale";
const char kOptionFreeType[] = "freetype";

Launcher *Launcher::InstanceSetter::Instance = nullptr;

std::unique_ptr<Launcher> Launcher::Create(int argc, char *argv[]) {
	return std::make_unique<Platform::Launcher>(argc, argv);
}

Launcher::Launcher(int argc, char *argv[])
: _argc(argc)
, _argv(argv)
, _arguments(readArguments(_argc, _argv))
, _baseIntegration(new BaseIntegration(_argc, _argv))
, _initialWorkingDir(QDir::currentPath() + '/') {
	crl::toggle_fp_exceptions(true);

	base::Integration::Set(_baseIntegration);
}

Launcher::~Launcher() {
	base::Integration::Set(nullptr);
	InstanceSetter::Instance = nullptr;
}

void Launcher::init() {
	prepareSettings();
	initQtMessageLogging();

	QApplication::setApplicationName(u"BeyGramDesktop"_q);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	// fallback session management is useless for tdesktop since it doesn't have
	// any "are you sure you want to close this window?" dialogs
	// but it produces bugs like https://github.com/telegramdesktop/tdesktop/issues/5022
	// and https://github.com/telegramdesktop/tdesktop/issues/7549
	// and https://github.com/telegramdesktop/tdesktop/issues/948
	// more info: https://doc.qt.io/qt-5/qguiapplication.html#isFallbackSessionManagementEnabled
	QApplication::setFallbackSessionManagementEnabled(false);
#endif // Qt < 6.0.0

	initHook();
}

void Launcher::initHighDpi() {
#if QT_VERSION < QT_VERSION_CHECK(6, 2, 0)
	qputenv("QT_DPI_ADJUSTMENT_POLICY", "AdjustDpi");
#endif // Qt < 6.2.0

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	QApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);
#endif // Qt < 6.0.0

	if (OptionHighDpiDownscale.value()) {
		qputenv("QT_WIDGETS_HIGHDPI_DOWNSCALE", "1");
	} else {
		qunsetenv("QT_WIDGETS_HIGHDPI_DOWNSCALE");
	}

	if (OptionFractionalScalingEnabled.value()
			|| OptionHighDpiDownscale.value()) {
		QApplication::setHighDpiScaleFactorRoundingPolicy(
			Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
	} else {
		QApplication::setHighDpiScaleFactorRoundingPolicy(
			Qt::HighDpiScaleFactorRoundingPolicy::RoundPreferFloor);
	}
}

int Launcher::exec() {
	init();

	if (cLaunchMode() == LaunchModeFixPrevious) {
		return psFixPrevious();
	}

	// Before choosing the profile: a translocated bundle never sees its
	// original executable directory.
	if (!Platform::CheckAppTranslocation()) {
		return 0;
	}

#ifdef Q_OS_WIN
	// Resolve the explicit or installed profile before any log, crash or
	// settings call can create files beside BeyGram.exe.
	const auto standard = psAppDataPath();
	const auto requested = customWorkingDir() ? _customWorkingDir : standard;
	const auto standardProfile = !standard.isEmpty()
		&& QDir::cleanPath(requested).compare(
			QDir::cleanPath(standard), Qt::CaseInsensitive) == 0;
	if ((_adoptLegacyProfile && !customWorkingDir())
		|| !OpenBeyGramProfile(requested, standardProfile, _adoptLegacyProfile)) {
		qWarning("BeyGram refused an unavailable or unowned profile directory.");
		return 1;
	}
	const auto canonical = QFileInfo(requested).canonicalFilePath();
	if (canonical.isEmpty()) {
		return 1;
	}
	cForceWorkingDir(canonical);
#endif // Q_OS_WIN

	// Must be started before Platform is started.
	Logs::start();
	base::options::init(cWorkingDir() + "tdata/experimental_options.json");

	// Must be called after options are inited.
	initHighDpi();
	initFFmpegMessageLogging();

	if (Logs::DebugEnabled()) {
		const auto openalLogPath = QDir::toNativeSeparators(
			cWorkingDir() + u"DebugLogs/last_openal_log.txt"_q);

		qputenv("ALSOFT_LOGLEVEL", "3");

#ifdef Q_OS_WIN
		_wputenv_s(
			L"ALSOFT_LOGFILE",
			openalLogPath.toStdWString().c_str());
#else // Q_OS_WIN
		qputenv(
			"ALSOFT_LOGFILE",
			QFile::encodeName(openalLogPath));
#endif // !Q_OS_WIN
	}

	// Must be started before Sandbox is created.
	Platform::start();
	ThirdParty::start();
	auto result = executeApplication();

	DEBUG_LOG(("Telegram finished, result: %1").arg(result));

	if (!UpdaterDisabled() && cRestartingUpdate()) {
		DEBUG_LOG(("Sandbox Info: executing updater to install update."));
		if (!launchUpdater(UpdaterLaunch::PerformUpdate)) {
			base::Platform::DeleteDirectory(cWorkingDir() + u"tupdates/temp"_q);
		}
	} else if (cRestarting()) {
		DEBUG_LOG(("Sandbox Info: executing Telegram because of restart."));
		launchUpdater(UpdaterLaunch::JustRelaunch);
	}

	CrashReports::Finish();
	ThirdParty::finish();
	Platform::finish();
	Logs::finish();
#ifdef BEYGRAM_DESKTOP_OTA_AVAILABLE
	BeyGramOta::LaunchPreparedAfterShutdown();
#endif

	return result;
}

bool Launcher::validateCustomWorkingDir() {
	if (customWorkingDir()) {
		if (_customWorkingDir == cWorkingDir()) {
			_customWorkingDir = QString();
			return false;
		}
		cForceWorkingDir(_customWorkingDir);
		return true;
	}
	return false;
}

void Launcher::workingFolderReady() {
	srand((unsigned int)time(nullptr));

	ComputeDebugMode();
	ComputeExternalUpdater();
	ComputeInstallBetaVersions();
	ComputeInstallationTag();
}

void Launcher::writeDebugModeSetting() {
	WriteDebugModeSetting();
}

void Launcher::writeInstallBetaVersionsSetting() {
	WriteInstallBetaVersionsSetting();
}

#ifndef Q_OS_WIN
bool Launcher::checkPortableVersionFolder() {
	return CheckPortableVersionFolder();
}
#endif // !Q_OS_WIN

QStringList Launcher::readArguments(int argc, char *argv[]) const {
	Expects(argc >= 0);

	if (const auto native = readArgumentsHook(argc, argv)) {
		return *native;
	}

	auto result = QStringList();
	result.reserve(argc);
	for (auto i = 0; i != argc; ++i) {
		result.push_back(base::FromUtf8Safe(argv[i]));
	}
	return result;
}

const QStringList &Launcher::arguments() const {
	return _arguments;
}

QString Launcher::initialWorkingDir() const {
	return _initialWorkingDir;
}

bool Launcher::customWorkingDir() const {
	return !_customWorkingDir.isEmpty();
}

void Launcher::prepareSettings() {
	auto path = base::Platform::CurrentExecutablePath(_argc, _argv);
	LOG(("Executable path before check: %1").arg(path));
	if (cExeName().isEmpty()) {
		LOG(("WARNING: Could not compute executable path, some features will be disabled."));
	}

	processArguments();
}

void Launcher::initQtMessageLogging() {
	static QtMessageHandler OriginalMessageHandler = nullptr;
	OriginalMessageHandler = qInstallMessageHandler([](
			QtMsgType type,
			const QMessageLogContext &context,
			const QString &msg) {
		if (OriginalMessageHandler) {
			OriginalMessageHandler(type, context, msg);
		}
		// Warnings carry RHI and DirectComposition diagnostics of user reports.
		if (Logs::DebugEnabled()
			|| !Logs::started()
			|| type == QtWarningMsg
			|| type == QtCriticalMsg) {
			if (!Logs::WritingEntry()) {
				// Sometimes Qt logs something inside our own logging.
				LOG((msg));
			}
		}
	});
}

void Launcher::initFFmpegMessageLogging() {
	av_log_set_level(AV_LOG_WARNING);
	av_log_set_callback([](void *ptr, int level, const char *fmt, va_list vl) {
		va_list copy;
		va_copy(copy, vl);
		av_log_default_callback(ptr, level, fmt, copy);
		va_end(copy);

		// The callback is called for all the levels, we filter ourselves,
		// the color tint is in the high byte of the level.
		if (!Logs::DebugEnabled() || (level & 0xff) > av_log_get_level()) {
			return;
		}

		// One message can be logged in several calls and it can be cut
		// together with the trailing newline, so check the full length.
		thread_local auto prefix = 1;
		thread_local auto accumulated = QByteArray();
		char line[1024] = { 0 };
		const auto length = av_log_format_line2(
			ptr, level, fmt, vl, line, sizeof(line), &prefix);
		accumulated.append(line);
		if (accumulated.endsWith('\n') || length >= int(sizeof(line))) {
			const auto msg = accumulated.trimmed();
			accumulated.clear();
			LOG((QString::fromUtf8(msg)));
		}
	});
}

uint64 Launcher::installationTag() const {
	return InstallationTag;
}

QByteArray Launcher::instanceHash() const {
	static const auto Result = [&] {
		QByteArray h(32, 0);
#ifdef Q_OS_WIN
		// Different copies of BeyGram.exe must not open the same profile.
		const auto path = QFile::encodeName(
			QDir::cleanPath(cWorkingDir()).toCaseFolded());
		hashMd5Hex(path.constData(), path.size(), h.data());
#else // Q_OS_WIN
		if (customWorkingDir()) {
			const auto d = QFile::encodeName(
				QDir(cWorkingDir()).absolutePath());
			hashMd5Hex(d.constData(), d.size(), h.data());
		} else {
			const auto f = QFile::encodeName(cExeDir() + cExeName());
			hashMd5Hex(f.constData(), f.size(), h.data());
		}
#endif // Q_OS_WIN
		return h;
	}();
	return Result;
}

void Launcher::processArguments() {
	enum class KeyFormat {
		NoValues,
		OneValue,
		AllLeftValues,
	};
	auto parseMap = std::map<QByteArray, KeyFormat> {
		{ "-debug"          , KeyFormat::NoValues },
		{ "-testagent"      , KeyFormat::NoValues },
		{ Platform::kUntranslocatedArgument, KeyFormat::NoValues },
		{ "-key"            , KeyFormat::OneValue },
		{ "-autostart"      , KeyFormat::NoValues },
		{ "-fixprevious"    , KeyFormat::NoValues },
		{ "-cleanup"        , KeyFormat::NoValues },
		{ "-noupdate"       , KeyFormat::NoValues },
		{ "-tosettings"     , KeyFormat::NoValues },
		{ "-startintray"    , KeyFormat::NoValues },
		{ "-quit"           , KeyFormat::NoValues },
		{ "-workdir"        , KeyFormat::OneValue },
#ifdef Q_OS_WIN
		{ "-adopt-beygram-profile", KeyFormat::NoValues },
#endif // Q_OS_WIN
		{ "--"              , KeyFormat::AllLeftValues },
		{ "-scale"          , KeyFormat::OneValue },
	};
	auto parseResult = QMap<QByteArray, QStringList>();
	auto parsingKey = QByteArray();
	auto parsingFormat = KeyFormat::NoValues;
	for (auto i = _arguments.cbegin(); i != _arguments.cend(); ++i) {
		if (i == _arguments.cbegin()) {
			continue;
		}
		const auto &argument = *i;
		switch (parsingFormat) {
		case KeyFormat::OneValue: {
			parseResult[parsingKey] = QStringList(argument.mid(0, 8192));
			parsingFormat = KeyFormat::NoValues;
		} break;
		case KeyFormat::AllLeftValues: {
			parseResult[parsingKey].push_back(argument.mid(0, 8192));
		} break;
		case KeyFormat::NoValues: {
			parsingKey = argument.toLatin1();
			auto it = parseMap.find(parsingKey);
			if (it != parseMap.end()) {
				parsingFormat = it->second;
				parseResult[parsingKey] = QStringList();
				continue;
			}
			parseResult["--"].push_back(argument.mid(0, 8192));
		} break;
		}
	}

	static const auto RegExp = QRegularExpression("[^a-z0-9\\-_]");
	gTestAgent = parseResult.contains("-testagent");
	gDebugMode = parseResult.contains("-debug") || gTestAgent;
	gKeyFile = parseResult
		.value("-key", {})
		.join(QString())
		.toLower()
		.replace(RegExp, {});
	gLaunchMode = parseResult.contains("-autostart") ? LaunchModeAutoStart
		: parseResult.contains("-fixprevious") ? LaunchModeFixPrevious
		: parseResult.contains("-cleanup") ? LaunchModeCleanup
		: LaunchModeNormal;
	gNoStartUpdate = parseResult.contains("-noupdate");
	gStartToSettings = parseResult.contains("-tosettings");
	gStartInTray = parseResult.contains("-startintray");
	gQuit = parseResult.contains("-quit");
#ifdef Q_OS_WIN
	_adoptLegacyProfile = parseResult.contains("-adopt-beygram-profile");
#endif // Q_OS_WIN
	_customWorkingDir = parseResult.value("-workdir", {}).join(QString());
	if (!_customWorkingDir.isEmpty()) {
		_customWorkingDir = QDir(_customWorkingDir).absolutePath() + '/';
	}

	const auto startUrls = parseResult.value("--", {});
	gStartUrls = startUrls | ranges::views::transform([&](const QString &url) {
		return QUrl::fromUserInput(url, _initialWorkingDir);
	}) | ranges::views::filter(&QUrl::isValid) | ranges::to<QList<QUrl>>;

	const auto scaleKey = parseResult.value("-scale", {});
	if (scaleKey.size() > 0) {
		using namespace style;
		const auto value = scaleKey[0].toInt();
		gConfigScale = ((value < kScaleMin) || (value > kScaleMax))
			? kScaleAuto
			: value;
	}
}

int Launcher::executeApplication() {
	FilteredCommandLineArguments arguments(_argc, _argv);
	Sandbox sandbox(arguments.count(), arguments.values());
	Ui::MainQueueProcessor processor;
	base::ConcurrentTimerEnvironment environment;
	return sandbox.start();
}

} // namespace Core
