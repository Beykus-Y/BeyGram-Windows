// Standalone contract test for the BeyGram desktop token engine.
#include "ui/beygram/beygram_theme.h"

#include <QtGui/QColor>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace {

using namespace Ui::BeyGram;

int gChecks = 0;
int gFailures = 0;

QColor ColorFromRgb(uint32_t rgb) {
	return QColor(
		static_cast<int>((rgb >> 16) & 0xFF),
		static_cast<int>((rgb >> 8) & 0xFF),
		static_cast<int>(rgb & 0xFF));
}

std::string ColorText(const QColor &color) {
	std::ostringstream out;
	out << '#' << std::hex << std::uppercase << std::setfill('0')
		<< std::setw(8) << color.rgba();
	return out.str();
}

std::string NumberText(double value) {
	std::ostringstream out;
	out << std::fixed << std::setprecision(3) << value;
	return out.str();
}

void Check(bool condition, const std::string &message) {
	++gChecks;
	if (!condition) {
		++gFailures;
		std::cerr << "FAIL: " << message << '\n';
	}
}

void CheckColor(
		const QColor &actual,
		const QColor &expected,
		const std::string &where) {
	Check(
		actual.rgba() == expected.rgba(),
		where + ": expected " + ColorText(expected)
			+ ", got " + ColorText(actual));
}

void CheckContrast(
		const QColor &foreground,
		const QColor &background,
		double minimum,
		const std::string &where) {
	const auto ratio = ContrastRatio(foreground, background);
	Check(
		ratio >= minimum,
		where + ": contrast " + NumberText(ratio)
			+ " < " + NumberText(minimum)
			+ " (" + ColorText(foreground) + " on "
			+ ColorText(background) + ")");
}

uint32_t ExpectedLerp(uint32_t from, uint32_t to, double amount) {
	const auto mix = [amount](uint32_t a, uint32_t b) {
		const auto value = static_cast<double>(a)
			+ (static_cast<double>(b) - static_cast<double>(a)) * amount;
		return static_cast<uint32_t>(std::clamp(
			static_cast<int>(std::lround(value)),
			0,
			255));
	};
	return (mix((from >> 16) & 0xFF, (to >> 16) & 0xFF) << 16)
		| (mix((from >> 8) & 0xFF, (to >> 8) & 0xFF) << 8)
		| mix(from & 0xFF, to & 0xFF);
}

struct ExpectedTokens {
	uint32_t bg;
	uint32_t surface;
	uint32_t surface2;
	uint32_t line;
	uint32_t text;
	uint32_t muted;
	uint32_t accent;
	uint32_t accentSoft;
	uint32_t accentInk;
	uint32_t onAccent;
	uint32_t bubbleOut;
	uint32_t ok;
	uint32_t okInk;
	uint32_t warn;
	uint32_t warnInk;
	uint32_t danger;
	uint32_t bubbleText;
	uint32_t bubbleTime;
};

ExpectedTokens WarmLightExpected() {
	return ExpectedTokens{
		.bg = 0xFAF8F5,
		.surface = 0xFFFFFF,
		.surface2 = 0xF3EFEA,
		.line = 0xECE7E0,
		.text = 0x1E1B18,
		.muted = 0x67625B,
		.accent = 0x6A4FDC,
		.accentSoft = 0xEEE9FE,
		.accentInk = 0x4B33B5,
		.onAccent = 0xFFFFFF,
		.bubbleOut = 0xE6DEFD,
		.ok = 0xDDF5EC,
		.okInk = 0x0F6B57,
		.warn = 0xFFF1D6,
		.warnInk = 0x7A4B00,
		.danger = 0xB42318,
		.bubbleText = 0x1E1B18,
		.bubbleTime = 0x67625B,
	};
}

ExpectedTokens WarmDarkExpected() {
	return ExpectedTokens{
		.bg = 0x161417,
		.surface = 0x1F1C21,
		.surface2 = 0x2A262C,
		.line = 0x2E2A30,
		.text = 0xF3EFEA,
		.muted = 0xA39C95,
		.accent = 0xA894FF,
		.accentSoft = 0x2D2750,
		.accentInk = 0xCFC4FF,
		.onAccent = 0x16131F,
		.bubbleOut = 0x2E2952,
		.ok = 0x15332B,
		.okInk = 0x8BE0CF,
		.warn = 0x3A2D16,
		.warnInk = 0xFFD28A,
		.danger = 0xF97066,
		.bubbleText = 0xF3EFEA,
		.bubbleTime = 0xA39C95,
	};
}

ExpectedTokens GraphiteLightExpected() {
	return ExpectedTokens{
		.bg = 0xF5F6F8,
		.surface = 0xFFFFFF,
		.surface2 = 0xECEEF2,
		.line = 0xDFE2E8,
		.text = 0x1B1D22,
		.muted = 0x596170,
		.accent = 0x3B5BDB,
		.accentSoft = 0xE3E9FB,
		.accentInk = 0x2B45A8,
		.onAccent = 0xFFFFFF,
		.bubbleOut = 0xDCE4F8,
		.ok = 0xDDF3EA,
		.okInk = 0x0F6B57,
		.warn = 0xFFF1D6,
		.warnInk = 0x7A4B00,
		.danger = 0xB42318,
		.bubbleText = 0x1B1D22,
		.bubbleTime = 0x596170,
	};
}

ExpectedTokens GraphiteDarkExpected() {
	return ExpectedTokens{
		.bg = 0x16181C,
		.surface = 0x1F2227,
		.surface2 = 0x2A2E35,
		.line = 0x2C3038,
		.text = 0xEEF0F3,
		.muted = 0x9AA1AC,
		.accent = 0x8FA6FF,
		.accentSoft = 0x26305A,
		.accentInk = 0xC5D1FF,
		.onAccent = 0x111527,
		.bubbleOut = 0x2A3360,
		.ok = 0x15332B,
		.okInk = 0x8BE0CF,
		.warn = 0x3A2D16,
		.warnInk = 0xFFD28A,
		.danger = 0xF97066,
		.bubbleText = 0xEEF0F3,
		.bubbleTime = 0x9AA1AC,
	};
}

ExpectedTokens AmoledExpected(ExpectedTokens dark) {
	dark.bg = 0x000000;
	dark.surface = 0x121214;
	dark.surface2 = 0x1C1C20;
	dark.line = 0x26262B;
	return dark;
}

void CheckTokens(
		const ColorTokens &actual,
		const ExpectedTokens &expected,
		const std::string &where) {
	CheckColor(actual.bg, ColorFromRgb(expected.bg), where + ".bg");
	CheckColor(actual.surface, ColorFromRgb(expected.surface), where + ".surface");
	CheckColor(actual.surface2, ColorFromRgb(expected.surface2), where + ".surface2");
	CheckColor(actual.line, ColorFromRgb(expected.line), where + ".line");
	CheckColor(actual.text, ColorFromRgb(expected.text), where + ".text");
	CheckColor(actual.muted, ColorFromRgb(expected.muted), where + ".muted");
	CheckColor(actual.accent, ColorFromRgb(expected.accent), where + ".accent");
	CheckColor(actual.accentSoft, ColorFromRgb(expected.accentSoft), where + ".accentSoft");
	CheckColor(actual.accentInk, ColorFromRgb(expected.accentInk), where + ".accentInk");
	CheckColor(actual.onAccent, ColorFromRgb(expected.onAccent), where + ".onAccent");
	CheckColor(actual.bubbleOut, ColorFromRgb(expected.bubbleOut), where + ".bubbleOut");
	CheckColor(actual.ok, ColorFromRgb(expected.ok), where + ".ok");
	CheckColor(actual.okInk, ColorFromRgb(expected.okInk), where + ".okInk");
	CheckColor(actual.warn, ColorFromRgb(expected.warn), where + ".warn");
	CheckColor(actual.warnInk, ColorFromRgb(expected.warnInk), where + ".warnInk");
	CheckColor(actual.danger, ColorFromRgb(expected.danger), where + ".danger");
	CheckColor(actual.bubbleText, ColorFromRgb(expected.bubbleText), where + ".bubbleText");
	CheckColor(actual.bubbleTime, ColorFromRgb(expected.bubbleTime), where + ".bubbleTime");
}

void CheckTokensEqual(
		const ColorTokens &actual,
		const ColorTokens &expected,
		const std::string &where) {
	CheckColor(actual.bg, expected.bg, where + ".bg");
	CheckColor(actual.surface, expected.surface, where + ".surface");
	CheckColor(actual.surface2, expected.surface2, where + ".surface2");
	CheckColor(actual.line, expected.line, where + ".line");
	CheckColor(actual.text, expected.text, where + ".text");
	CheckColor(actual.muted, expected.muted, where + ".muted");
	CheckColor(actual.accent, expected.accent, where + ".accent");
	CheckColor(actual.accentSoft, expected.accentSoft, where + ".accentSoft");
	CheckColor(actual.accentInk, expected.accentInk, where + ".accentInk");
	CheckColor(actual.onAccent, expected.onAccent, where + ".onAccent");
	CheckColor(actual.bubbleOut, expected.bubbleOut, where + ".bubbleOut");
	CheckColor(actual.ok, expected.ok, where + ".ok");
	CheckColor(actual.okInk, expected.okInk, where + ".okInk");
	CheckColor(actual.warn, expected.warn, where + ".warn");
	CheckColor(actual.warnInk, expected.warnInk, where + ".warnInk");
	CheckColor(actual.danger, expected.danger, where + ".danger");
	CheckColor(actual.bubbleText, expected.bubbleText, where + ".bubbleText");
	CheckColor(actual.bubbleTime, expected.bubbleTime, where + ".bubbleTime");
}

void TestPresetTokens() {
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Light, false),
		WarmLightExpected(),
		"Warm Light");
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Dark, false),
		WarmDarkExpected(),
		"Warm Dark");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Light, false),
		GraphiteLightExpected(),
		"Graphite Light");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Dark, false),
		GraphiteDarkExpected(),
		"Graphite Dark");
}

void TestAmoledTokens() {
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Amoled, false),
		AmoledExpected(WarmDarkExpected()),
		"Warm AMOLED");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Amoled, false),
		AmoledExpected(GraphiteDarkExpected()),
		"Graphite AMOLED");
}

void TestModeResolution() {
	Check(
		!IsDarkMode(ThemeMode::FollowSystem, false),
		"FollowSystem follows a light system");
	Check(
		IsDarkMode(ThemeMode::FollowSystem, true),
		"FollowSystem follows a dark system");
	Check(
		!IsDarkMode(ThemeMode::Light, true),
		"Light ignores a dark system");
	Check(
		IsDarkMode(ThemeMode::Dark, false),
		"Dark ignores a light system");
	Check(
		IsDarkMode(ThemeMode::Amoled, false),
		"Amoled is dark even on a light system");
	Check(
		IsDarkMode(ThemeMode::Amoled, true),
		"Amoled is dark on a dark system");

	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::FollowSystem, false),
		WarmLightExpected(),
		"Warm FollowSystem light");
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::FollowSystem, true),
		WarmDarkExpected(),
		"Warm FollowSystem dark");
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Light, true),
		WarmLightExpected(),
		"Warm Light ignores systemDark");
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Dark, false),
		WarmDarkExpected(),
		"Warm Dark ignores systemDark");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Light, true),
		GraphiteLightExpected(),
		"Graphite Light ignores systemDark");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Dark, false),
		GraphiteDarkExpected(),
		"Graphite Dark ignores systemDark");
	CheckTokens(
		TokensFor(ThemePreset::Warm, ThemeMode::Amoled, true),
		AmoledExpected(WarmDarkExpected()),
		"Warm Amoled ignores systemDark");
	CheckTokens(
		TokensFor(ThemePreset::Graphite, ThemeMode::Amoled, true),
		AmoledExpected(GraphiteDarkExpected()),
		"Graphite Amoled ignores systemDark");

	for (const auto preset : { ThemePreset::Warm, ThemePreset::Graphite }) {
		const auto tokens = TokensFor(preset, ThemeMode::Amoled, false);
		Check(
			tokens.bg.rgba() == ColorFromRgb(0x000000).rgba(),
			"AMOLED background is pure black");
		Check(
			ContrastRatio(tokens.text, tokens.bg) > 1.0,
			"AMOLED text is brighter than the black background");
	}
}

void TestContrastRatio() {
	const auto black = ColorFromRgb(0x000000);
	const auto white = ColorFromRgb(0xFFFFFF);
	Check(
		std::abs(ContrastRatio(black, white) - 21.0) <= 0.01,
		"black on white contrast is 21");
	Check(
		std::abs(ContrastRatio(white, white) - 1.0) <= 0.01,
		"white on white contrast is 1");
	Check(
		std::abs(ContrastRatio(white, black) - ContrastRatio(black, white)) <= 1e-9,
		"contrast ratio is symmetric");
	Check(
		std::abs(kMinTextContrast - 4.5) <= 1e-9,
		"minimum text contrast is 4.5");
	Check(
		std::abs(kMinAccentContrast - 3.0) <= 1e-9,
		"minimum accent contrast is 3.0");
}

void TestLerpAndReadableOnColor() {
	const auto start = QColor(10, 20, 30, 128);
	const auto finish = QColor(110, 220, 255, 0);
	const auto quarter = LerpColor(start, finish, 0.25);
	CheckColor(quarter, QColor(35, 70, 86, 255), "sRGB lerp rounds and forces opaque");
	CheckColor(LerpColor(start, finish, 0.0), QColor(10, 20, 30, 255), "lerp at 0");
	CheckColor(LerpColor(start, finish, 1.0), QColor(110, 220, 255, 255), "lerp at 1");
	CheckColor(
		LerpColor(ColorFromRgb(0xFFFFFF), ColorFromRgb(0x000000), 2.0),
		ColorFromRgb(0x000000),
		"lerp clamps above 1");
	CheckColor(
		LerpColor(ColorFromRgb(0xFFFFFF), ColorFromRgb(0x000000), -1.0),
		ColorFromRgb(0xFFFFFF),
		"lerp clamps below 0");
	CheckColor(
		ReadableOnColor(ColorFromRgb(0xFFEB3B)),
		ColorFromRgb(0x000000),
		"readable ink on yellow is black");
	CheckColor(
		ReadableOnColor(ColorFromRgb(0x1B3A8A)),
		ColorFromRgb(0xFFFFFF),
		"readable ink on dark blue is white");
	CheckColor(
		ReadableOnColor(ColorFromRgb(0xFFFFFF)),
		ColorFromRgb(0x000000),
		"readable ink on white is black");
	CheckColor(
		ReadableOnColor(ColorFromRgb(0x000000)),
		ColorFromRgb(0xFFFFFF),
		"readable ink on black is white");
}

void TestNoOverridesLeavesTokensUnchanged() {
	const auto light = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	CheckTokensEqual(
		WithOverrides(light, std::nullopt, std::nullopt, false),
		light,
		"Light with no overrides");
	const auto dark = TokensFor(ThemePreset::Warm, ThemeMode::Dark, false);
	CheckTokensEqual(
		WithOverrides(dark, std::nullopt, std::nullopt, true),
		dark,
		"Dark with no overrides");
}

void TestAccentBringsItsDerivedRoles() {
	const auto base = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	const auto red = ColorFromRgb(0xD6336C);
	const auto result = WithOverrides(base, red, std::nullopt, false);
	CheckColor(result.accent, red, "picked accent is kept opaque");
	Check(
		result.bubbleOut.rgba() != base.bubbleOut.rgba(),
		"picked accent changes bubbleOut");
	CheckColor(result.bg, base.bg, "picked accent keeps bg");
	CheckColor(
		result.accentSoft,
		ColorFromRgb(ExpectedLerp(0xFAF8F5, 0xD6336C, 0.14)),
		"picked accent derives light accentSoft");
	CheckColor(
		result.bubbleOut,
		ColorFromRgb(ExpectedLerp(0xFAF8F5, 0xD6336C, 0.20)),
		"picked accent derives light bubbleOut");
	CheckContrast(
		result.accentInk,
		result.accentSoft,
		kMinTextContrast,
		"accentInk on accentSoft");
	CheckContrast(
		result.onAccent,
		result.accent,
		kMinTextContrast,
		"onAccent on accent");
	CheckColor(result.text, base.text, "picked accent keeps text");
	CheckColor(result.bubbleText, base.bubbleText, "picked accent keeps bubbleText");
	CheckColor(result.bubbleTime, base.bubbleTime, "picked accent keeps bubbleTime");

	const auto baseDark = TokensFor(ThemePreset::Warm, ThemeMode::Dark, false);
	const auto darkResult = WithOverrides(baseDark, red, std::nullopt, true);
	CheckColor(
		darkResult.accentSoft,
		ColorFromRgb(ExpectedLerp(0x161417, 0xD6336C, 0.22)),
		"picked accent derives dark accentSoft");
	CheckColor(
		darkResult.bubbleOut,
		ColorFromRgb(ExpectedLerp(0x161417, 0xD6336C, 0.28)),
		"picked accent derives dark bubbleOut");
	CheckContrast(
		darkResult.accentInk,
		darkResult.accentSoft,
		kMinTextContrast,
		"dark accentInk on accentSoft");
	CheckContrast(
		darkResult.onAccent,
		darkResult.accent,
		kMinTextContrast,
		"dark onAccent on accent");
}

void TestTextOnAccentIsTheMoreReadableOfBlackAndWhite() {
	const auto base = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	const auto yellow = WithOverrides(
		base,
		ColorFromRgb(0xFFEB3B),
		std::nullopt,
		false);
	CheckColor(
		yellow.onAccent,
		ColorFromRgb(0x000000),
		"onAccent for yellow is black");
	CheckContrast(
		yellow.onAccent,
		yellow.accent,
		kMinTextContrast,
		"black on yellow accent");

	const auto blue = WithOverrides(
		base,
		ColorFromRgb(0x1B3A8A),
		std::nullopt,
		false);
	CheckColor(
		blue.onAccent,
		ColorFromRgb(0xFFFFFF),
		"onAccent for dark blue is white");
	CheckContrast(
		blue.onAccent,
		blue.accent,
		kMinTextContrast,
		"white on dark blue accent");
}

void TestBubbleColorOverrides() {
	const auto base = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	const auto accent = ColorFromRgb(0x3B5BDB);
	const auto bubble = ColorFromRgb(0xFFFFE8C2);
	const auto won = WithOverrides(base, accent, bubble, false);
	CheckColor(won.bubbleOut, bubble, "picked bubble wins over accent-derived bubble");
	CheckColor(
		won.accent,
		accent,
		"picked accent still applies when bubble wins");

	const auto darkBubble = ColorFromRgb(0x2E2952);
	const auto dropped = WithOverrides(base, std::nullopt, darkBubble, false);
	CheckColor(
		dropped.bubbleOut,
		base.bubbleOut,
		"unreadable bubble falls back to the preset one");
	Check(
		ContrastRatio(base.bubbleText, darkBubble) < kMinTextContrast,
		"dark bubble under light-theme text is unreadable");

	const auto white = ColorFromRgb(0xFFFFFF);
	const auto neither = WithOverrides(base, std::nullopt, darkBubble, false, white);
	CheckColor(
		neither.bubbleOut,
		base.bubbleOut,
		"bubble dropped when neither picked nor theme text reads on it");
	CheckColor(
		neither.bubbleText,
		base.bubbleText,
		"unreadable text stays at the theme default with the dropped bubble");

	const auto red = ColorFromRgb(0xD6336C);
	const auto accentOnlyUnreadableBubble = WithOverrides(
		base,
		red,
		darkBubble,
		false);
	CheckColor(
		accentOnlyUnreadableBubble.bubbleOut,
		WithOverrides(base, red, std::nullopt, false).bubbleOut,
		"dropped bubble keeps the accent-derived bubble colour");
}

void TestPickedMessageColors() {
	const auto base = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	const auto ink = ColorFromRgb(0x1A1714);
	const auto white = ColorFromRgb(0xFFFFFF);
	const auto grey = ColorFromRgb(0x67625B);

	const auto withInk = WithOverrides(
		base,
		std::nullopt,
		std::nullopt,
		false,
		ink);
	CheckColor(
		withInk.bubbleText,
		ink,
		"picked message text that reads on both bubbles is kept");

	const auto withWhite = WithOverrides(
		base,
		std::nullopt,
		std::nullopt,
		false,
		white);
	CheckColor(
		withWhite.bubbleText,
		base.bubbleText,
		"white picked message text is dropped in light mode");

	const auto withGreyTime = WithOverrides(
		base,
		std::nullopt,
		std::nullopt,
		false,
		std::nullopt,
		grey);
	CheckColor(
		withGreyTime.bubbleTime,
		grey,
		"picked grey message time is kept");
	const auto withInkTime = WithOverrides(
		base,
		std::nullopt,
		std::nullopt,
		false,
		std::nullopt,
		ink);
	CheckColor(
		withInkTime.bubbleTime,
		ink,
		"picked readable message time differing from the default is kept");
	const auto withWhiteTime = WithOverrides(
		base,
		std::nullopt,
		std::nullopt,
		false,
		std::nullopt,
		white);
	CheckColor(
		withWhiteTime.bubbleTime,
		base.bubbleTime,
		"white picked message time is dropped in light mode");

	const auto bubble = ColorFromRgb(0xFFFFE8C2);
	const auto both = WithOverrides(
		base,
		std::nullopt,
		bubble,
		false,
		ink);
	CheckColor(both.bubbleOut, bubble, "picked bubble kept with readable ink text");
	CheckColor(both.bubbleText, ink, "picked text kept with picked readable bubble");
}

void TestMessageTextAlwaysReadsOnTheBubbles() {
	const std::array<std::optional<QColor>, 4> bubbles = {
		std::nullopt,
		ColorFromRgb(0xFFFFE8C2),
		ColorFromRgb(0x2E2952),
		ColorFromRgb(0xE6DEFD),
	};
	const std::array<std::optional<QColor>, 4> texts = {
		std::nullopt,
		ColorFromRgb(0x1A1714),
		ColorFromRgb(0xFFFFFF),
		ColorFromRgb(0xCFC4FF),
	};
	const auto describe = [](const std::optional<QColor> &color) {
		return color ? ColorText(*color) : std::string("preset");
	};
	const std::pair<const char *, ColorTokens> bases[] = {
		{ "Light", TokensFor(ThemePreset::Warm, ThemeMode::Light, false) },
		{ "Dark", TokensFor(ThemePreset::Warm, ThemeMode::Dark, false) },
	};
	for (const auto &[baseName, base] : bases) {
		for (const auto &bubble : bubbles) {
			for (const auto &text : texts) {
				const auto result = WithOverrides(
					base,
					std::nullopt,
					bubble,
					false,
					text);
				const auto where = std::string(baseName)
					+ " bubble " + describe(bubble)
					+ ", text " + describe(text);
				CheckContrast(
					result.bubbleText,
					result.bubbleOut,
					kMinTextContrast,
					where + " on bubbleOut");
				CheckContrast(
					result.bubbleText,
					result.surface,
					kMinTextContrast,
					where + " on surface");
			}
		}
	}
}

void TestPresetsRaiseNoWarning() {
	const std::pair<const char *, ColorTokens> presets[] = {
		{ "Warm Light", TokensFor(ThemePreset::Warm, ThemeMode::Light, false) },
		{ "Warm Dark", TokensFor(ThemePreset::Warm, ThemeMode::Dark, false) },
		{ "Graphite Light", TokensFor(ThemePreset::Graphite, ThemeMode::Light, false) },
		{ "Graphite Dark", TokensFor(ThemePreset::Graphite, ThemeMode::Dark, false) },
	};
	for (const auto &[name, tokens] : presets) {
		CheckContrast(
			tokens.accent,
			tokens.bg,
			kMinAccentContrast,
			std::string(name) + " accent on bg");
		CheckContrast(
			tokens.bubbleText,
			tokens.bubbleOut,
			kMinTextContrast,
			std::string(name) + " bubbleText on bubbleOut");
		CheckContrast(
			tokens.bubbleText,
			tokens.surface,
			kMinTextContrast,
			std::string(name) + " bubbleText on surface");
	}
}

void TestEveryChoiceKeepsItsTextReadable() {
	const auto presetName = [](ThemePreset preset) {
		return (preset == ThemePreset::Warm) ? "Warm" : "Graphite";
	};
	const auto modeName = [](ThemeMode mode) {
		switch (mode) {
		case ThemeMode::FollowSystem: return "FollowSystem";
		case ThemeMode::Light: return "Light";
		case ThemeMode::Dark: return "Dark";
		case ThemeMode::Amoled: return "Amoled";
		}
		return "Unknown";
	};
	const ThemePreset presets[] = { ThemePreset::Warm, ThemePreset::Graphite };
	const ThemeMode modes[] = {
		ThemeMode::FollowSystem,
		ThemeMode::Light,
		ThemeMode::Dark,
		ThemeMode::Amoled,
	};
	for (const auto preset : presets) {
		for (const auto mode : modes) {
			for (const auto systemDark : { false, true }) {
				const auto tokens = TokensFor(preset, mode, systemDark);
				const auto where = std::string(presetName(preset))
					+ ", " + modeName(mode)
					+ ", system dark = "
					+ (systemDark ? "true" : "false");
				const std::pair<const char *, QColor> fills[] = {
					{ "bg", tokens.bg },
					{ "surface", tokens.surface },
					{ "surface2", tokens.surface2 },
					{ "bubbleOut", tokens.bubbleOut },
				};
				for (const auto &[fillName, fill] : fills) {
					CheckContrast(
						tokens.text,
						fill,
						kMinTextContrast,
						"text on " + where + " (" + fillName + ")");
					CheckContrast(
						tokens.muted,
						fill,
						kMinTextContrast,
						"muted text on " + where + " (" + fillName + ")");
				}
				CheckContrast(
					tokens.accent,
					tokens.bg,
					kMinTextContrast,
					"accent on " + where);
				CheckContrast(
					tokens.onAccent,
					tokens.accent,
					kMinTextContrast,
					"label on accent on " + where);
				CheckContrast(
					tokens.accentInk,
					tokens.accentSoft,
					kMinTextContrast,
					"accent text on soft accent on " + where);
				CheckContrast(
					tokens.okInk,
					tokens.ok,
					kMinTextContrast,
					"ok text on " + where);
				CheckContrast(
					tokens.warnInk,
					tokens.warn,
					kMinTextContrast,
					"warning text on " + where);
				CheckContrast(
					tokens.danger,
					tokens.bg,
					kMinTextContrast,
					"danger on " + where);
			}
		}
	}
}

void TestTokensForWithOverrides() {
	const auto accent = ColorFromRgb(0xD6336C);
	const auto bubble = ColorFromRgb(0xFFFFE8C2);
	const auto text = ColorFromRgb(0x1A1714);
	const auto time = ColorFromRgb(0x67625B);
	const auto throughLight = TokensFor(
		ThemePreset::Warm,
		ThemeMode::Light,
		false,
		accent,
		bubble,
		text,
		time);
	const auto directLight = WithOverrides(
		TokensFor(ThemePreset::Warm, ThemeMode::Light, false),
		accent,
		bubble,
		false,
		text,
		time);
	CheckTokensEqual(throughLight, directLight, "TokensFor overrides match WithOverrides");

	const auto throughDark = TokensFor(
		ThemePreset::Warm,
		ThemeMode::Dark,
		false,
		accent);
	const auto directDark = WithOverrides(
		TokensFor(ThemePreset::Warm, ThemeMode::Dark, false),
		accent,
		std::nullopt,
		true);
	CheckTokensEqual(throughDark, directDark, "TokensFor dark overrides pass dark=true");

	const auto throughSystemDark = TokensFor(
		ThemePreset::Warm,
		ThemeMode::FollowSystem,
		true,
		accent);
	const auto directSystemDark = WithOverrides(
		TokensFor(ThemePreset::Warm, ThemeMode::FollowSystem, true),
		accent,
		std::nullopt,
		true);
	CheckTokensEqual(
		throughSystemDark,
		directSystemDark,
		"TokensFor FollowSystem uses systemDark for accent derivation");

	const auto throughAmoled = TokensFor(
		ThemePreset::Graphite,
		ThemeMode::Amoled,
		false,
		accent);
	const auto directAmoled = WithOverrides(
		TokensFor(ThemePreset::Graphite, ThemeMode::Amoled, false),
		accent,
		std::nullopt,
		true);
	CheckTokensEqual(
		throughAmoled,
		directAmoled,
		"TokensFor Amoled passes dark=true");
}

} // namespace

int main() {
	TestPresetTokens();
	TestAmoledTokens();
	TestModeResolution();
	TestContrastRatio();
	TestLerpAndReadableOnColor();
	TestNoOverridesLeavesTokensUnchanged();
	TestAccentBringsItsDerivedRoles();
	TestTextOnAccentIsTheMoreReadableOfBlackAndWhite();
	TestBubbleColorOverrides();
	TestPickedMessageColors();
	TestMessageTextAlwaysReadsOnTheBubbles();
	TestPresetsRaiseNoWarning();
	TestEveryChoiceKeepsItsTextReadable();
	TestTokensForWithOverrides();

	if (gFailures > 0) {
		std::cerr << gFailures << " of " << gChecks << " checks failed\n";
		return 1;
	}
	std::cout << "All " << gChecks << " checks passed\n";
	return 0;
}
