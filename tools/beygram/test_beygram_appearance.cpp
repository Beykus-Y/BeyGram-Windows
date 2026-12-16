/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_appearance.h"

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace {

int Failures = 0;

void Check(bool ok, const char *what) {
	if (!ok) {
		++Failures;
		std::fprintf(stderr, "FAIL: %s\n", what);
	}
}

bool SameColor(const QColor &a, const QColor &b) {
	const auto x = a.toRgb();
	const auto y = b.toRgb();
	return x.red() == y.red()
		&& x.green() == y.green()
		&& x.blue() == y.blue()
		&& x.alpha() == y.alpha();
}

QColor Hex(int rgb) {
	return QColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

} // namespace

int main() {
	using namespace Ui::BeyGram;

	const auto light = TokensFor(ThemePreset::Warm, ThemeMode::Light, false);
	const auto dark = TokensFor(ThemePreset::Warm, ThemeMode::Dark, false);
	const auto amoled = TokensFor(ThemePreset::Graphite, ThemeMode::Amoled, false);

	// Custom colour swatches mirror the Android custom colours page.
	const auto accents = AccentChoices();
	Check(accents.size() == 8, "accent choices count");
	Check(SameColor(accents.front(), Hex(0x6A4FDC)), "first accent choice");
	Check(SameColor(accents.back(), Hex(0xC2410C)), "last accent choice");
	const auto bubbles = BubbleChoices();
	Check(bubbles.size() == 9, "bubble choices count");
	Check(SameColor(bubbles.front(), Hex(0xE6DEFD)), "first bubble choice");
	Check(SameColor(bubbles[7], Hex(0x2E2952)), "dark violet bubble choice");
	Check(SameColor(bubbles.back(), Hex(0x42182C)), "wine bubble choice");
	Check(TextChoices(false).size() == 2, "light text choices count");
	Check(SameColor(TextChoices(false)[1], Hex(0x4B33B5)), "light text indigo");
	Check(SameColor(TextChoices(true)[0], Hex(0xFFFFFF)), "dark text white");
	Check(SameColor(TextChoices(true)[1], Hex(0xCFC4FF)), "dark text lavender");
	Check(TimeChoices(false).size() == 3, "light time choices count");
	Check(SameColor(TimeChoices(false)[0], Hex(0x67625B)), "light time grey");
	Check(TimeChoices(true).size() == 3, "dark time choices count");
	Check(SameColor(TimeChoices(true)[0], Hex(0xC9C2BB)), "dark time light grey");

	// JSON round-trip and tolerance to missing/damaged values.
	auto overrides = AppearanceOverrides();
	Check(overrides.empty(), "default overrides empty");
	overrides.accentColor = Hex(0xD6336C);
	overrides.outgoingBubbleColor = Hex(0xFFE8C2);
	overrides.messageTextColor = Hex(0x1A1714);
	overrides.messageTimeColor = Hex(0x67625B);
	const auto json = ToJson(overrides);
	Check(json.value("accent_color").toString() == "#d6336c", "json accent hex");
	const auto parsed = FromJson(json);
	Check(parsed == overrides, "json round-trip");
	Check(!parsed.empty(), "round-tripped overrides non-empty");
	const auto damaged = FromJson(QJsonObject{
		{ "accent_color", 123 },
		{ "outgoing_bubble_color", "#zzzzzz" },
		{ "message_text_color", QJsonValue::Null },
	});
	Check(damaged.empty(), "damaged json falls back to defaults");
	const auto missing = FromJson(QJsonObject());
	Check(missing.empty(), "missing json keys fall back to defaults");

	// Readability rules (WCAG 4.5:1 body text, 3:1 accent over background).
	const auto clean = GetContrastIssues(light, std::nullopt, std::nullopt, std::nullopt);
	Check(!clean.any() && !clean.blocking(), "preset tokens raise no contrast issue");
	const auto red = WithOverrides(light, Hex(0xD6336C), std::nullopt, false);
	const auto redIssues = GetContrastIssues(
		red,
		std::nullopt,
		Hex(0xFFFFFF),
		std::nullopt);
	Check(!redIssues.accent && redIssues.messageColour && redIssues.blocking(),
		"unreadable picked message text blocks apply");
	const auto darkBubble = WithOverrides(light, std::nullopt, Hex(0x2E2952), false);
	Check(SameColor(darkBubble.bubbleOut, light.bubbleOut),
		"unreadable light-theme bubble falls back to preset");
	const auto darkBubbleIssues = GetContrastIssues(
		light,
		Hex(0x2E2952),
		std::nullopt,
		std::nullopt);
	Check(darkBubbleIssues.bubbleText && darkBubbleIssues.blocking(),
		"dark bubble under light text is flagged");
	const auto bubbleWithInk = WithOverrides(
		light,
		std::nullopt,
		Hex(0xFFE8C2),
		false,
		Hex(0x1A1714),
		std::nullopt);
	Check(SameColor(bubbleWithInk.bubbleOut, Hex(0xFFE8C2)),
		"readable picked bubble kept");
	Check(SameColor(bubbleWithInk.bubbleText, Hex(0x1A1714)),
		"readable picked message text kept");
	const auto paleTokens = WithOverrides(
		light,
		Hex(0xFAF8F5),
		std::nullopt,
		false);
	const auto paleIssues = GetContrastIssues(
		paleTokens,
		std::nullopt,
		std::nullopt,
		std::nullopt);
	Check(paleIssues.accent && paleIssues.any(), "pale accent warns");
	Check(!paleIssues.blocking(), "pale accent is a warning only");

	// Picked message text/time must always read on both bubbles after
	// override resolution, for every preset and brightness.
	for (const auto &base : { light, dark, amoled }) {
		for (const auto bubble : {
				std::optional<QColor>(),
				std::optional<QColor>(Hex(0xFFE8C2)),
				std::optional<QColor>(Hex(0x2E2952)),
			}) {
			for (const auto text : {
					std::optional<QColor>(),
					std::optional<QColor>(Hex(0x1A1714)),
					std::optional<QColor>(Hex(0xFFFFFF)),
					std::optional<QColor>(Hex(0xCFC4FF)),
				}) {
				const auto result = WithOverrides(base, std::nullopt, bubble, false, text);
				Check(ContrastRatio(result.bubbleText, result.bubbleOut)
					>= kMinTextContrast, "resolved bubble text contrast");
				Check(ContrastRatio(result.bubbleText, result.surface)
					>= kMinTextContrast, "resolved bubble text on surface");
			}
		}
	}

	// Palette overlay keys and values carried from resolved tokens.
	const auto overlay = OverridePaletteColors(bubbleWithInk);
	Check(!overlay.empty(), "override palette non-empty");
	auto map = std::unordered_map<QByteArray, QColor>();
	for (const auto &entry : overlay) {
		const auto inserted = map.emplace(entry.key, entry.color).second;
		Check(inserted, "override palette keys are unique");
		Check(entry.key.startsWith("") && !entry.key.isEmpty(), "palette key present");
	}
	Check(SameColor(map.at("msgOutBg"), bubbleWithInk.bubbleOut), "msgOutBg override");
	Check(SameColor(map.at("historyTextOutFg"), bubbleWithInk.bubbleText), "historyTextOutFg override");
	Check(SameColor(map.at("historyTextInFg"), bubbleWithInk.bubbleText), "historyTextInFg override");
	Check(SameColor(map.at("msgOutDateFg"), bubbleWithInk.bubbleTime), "msgOutDateFg override");
	Check(SameColor(map.at("msgInDateFg"), bubbleWithInk.bubbleTime), "msgInDateFg override");
	Check(SameColor(map.at("windowBgActive"), bubbleWithInk.accent), "windowBgActive override");
	Check(SameColor(map.at("activeButtonBg"), bubbleWithInk.accent), "activeButtonBg override");
	Check(SameColor(map.at("activeButtonFg"), bubbleWithInk.onAccent), "activeButtonFg override");
	Check(SameColor(map.at("dialogsBgActive"), bubbleWithInk.accentSoft), "dialogsBgActive override");
	Check(SameColor(map.at("windowActiveTextFg"), bubbleWithInk.accentInk), "windowActiveTextFg override");

	if (Failures != 0) {
		std::fprintf(stderr, "%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("All custom appearance checks passed\n");
	return 0;
}
