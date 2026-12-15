/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/beygram/beygram_theme.h"

#include <algorithm>
#include <cmath>

namespace Ui::BeyGram {
namespace {

[[nodiscard]] QColor FromHex(int rgb) {
	return QColor(
		(rgb >> 16) & 0xFF,
		(rgb >> 8) & 0xFF,
		rgb & 0xFF);
}

[[nodiscard]] QColor Opaque(QColor color) {
	color.setAlpha(255);
	return color;
}

[[nodiscard]] double ChannelLuminance(double value) {
	return (value <= 0.03928)
		? (value / 12.92)
		: std::pow((value + 0.055) / 1.055, 2.4);
}

[[nodiscard]] double Luminance(const QColor &color) {
	return 0.2126 * ChannelLuminance(color.redF())
		+ 0.7152 * ChannelLuminance(color.greenF())
		+ 0.0722 * ChannelLuminance(color.blueF());
}

[[nodiscard]] bool ReadsOnBubbles(
		const QColor &color,
		const QColor &outgoingBubble,
		const QColor &surface) {
	return ContrastRatio(color, surface) >= kMinTextContrast
		&& ContrastRatio(color, outgoingBubble) >= kMinTextContrast;
}

[[nodiscard]] QColor ReadableInk(
		const QColor &color,
		const QColor &background,
		const QColor &toward) {
	auto ink = color;
	auto step = 0;
	while (ContrastRatio(ink, background) < kMinTextContrast && step < 10) {
		++step;
		ink = LerpColor(color, toward, step / 10.);
	}
	return ink;
}

[[nodiscard]] ColorTokens WarmLightTokens() {
	auto tokens = ColorTokens();
	tokens.bg = FromHex(0xFAF8F5);
	tokens.surface = FromHex(0xFFFFFF);
	tokens.surface2 = FromHex(0xF3EFEA);
	tokens.line = FromHex(0xECE7E0);
	tokens.text = FromHex(0x1E1B18);
	tokens.muted = FromHex(0x67625B);
	tokens.accent = FromHex(0x6A4FDC);
	tokens.accentSoft = FromHex(0xEEE9FE);
	tokens.accentInk = FromHex(0x4B33B5);
	tokens.onAccent = FromHex(0xFFFFFF);
	tokens.bubbleOut = FromHex(0xE6DEFD);
	tokens.ok = FromHex(0xDDF5EC);
	tokens.okInk = FromHex(0x0F6B57);
	tokens.warn = FromHex(0xFFF1D6);
	tokens.warnInk = FromHex(0x7A4B00);
	tokens.danger = FromHex(0xB42318);
	tokens.bubbleText = tokens.text;
	tokens.bubbleTime = tokens.muted;
	return tokens;
}

[[nodiscard]] ColorTokens WarmDarkTokens() {
	auto tokens = ColorTokens();
	tokens.bg = FromHex(0x161417);
	tokens.surface = FromHex(0x1F1C21);
	tokens.surface2 = FromHex(0x2A262C);
	tokens.line = FromHex(0x2E2A30);
	tokens.text = FromHex(0xF3EFEA);
	tokens.muted = FromHex(0xA39C95);
	tokens.accent = FromHex(0xA894FF);
	tokens.accentSoft = FromHex(0x2D2750);
	tokens.accentInk = FromHex(0xCFC4FF);
	tokens.onAccent = FromHex(0x16131F);
	tokens.bubbleOut = FromHex(0x2E2952);
	tokens.ok = FromHex(0x15332B);
	tokens.okInk = FromHex(0x8BE0CF);
	tokens.warn = FromHex(0x3A2D16);
	tokens.warnInk = FromHex(0xFFD28A);
	tokens.danger = FromHex(0xF97066);
	tokens.bubbleText = tokens.text;
	tokens.bubbleTime = tokens.muted;
	return tokens;
}

[[nodiscard]] ColorTokens GraphiteLightTokens() {
	auto tokens = ColorTokens();
	tokens.bg = FromHex(0xF5F6F8);
	tokens.surface = FromHex(0xFFFFFF);
	tokens.surface2 = FromHex(0xECEEF2);
	tokens.line = FromHex(0xDFE2E8);
	tokens.text = FromHex(0x1B1D22);
	tokens.muted = FromHex(0x596170);
	tokens.accent = FromHex(0x3B5BDB);
	tokens.accentSoft = FromHex(0xE3E9FB);
	tokens.accentInk = FromHex(0x2B45A8);
	tokens.onAccent = FromHex(0xFFFFFF);
	tokens.bubbleOut = FromHex(0xDCE4F8);
	tokens.ok = FromHex(0xDDF3EA);
	tokens.okInk = FromHex(0x0F6B57);
	tokens.warn = FromHex(0xFFF1D6);
	tokens.warnInk = FromHex(0x7A4B00);
	tokens.danger = FromHex(0xB42318);
	tokens.bubbleText = tokens.text;
	tokens.bubbleTime = tokens.muted;
	return tokens;
}

[[nodiscard]] ColorTokens GraphiteDarkTokens() {
	auto tokens = ColorTokens();
	tokens.bg = FromHex(0x16181C);
	tokens.surface = FromHex(0x1F2227);
	tokens.surface2 = FromHex(0x2A2E35);
	tokens.line = FromHex(0x2C3038);
	tokens.text = FromHex(0xEEF0F3);
	tokens.muted = FromHex(0x9AA1AC);
	tokens.accent = FromHex(0x8FA6FF);
	tokens.accentSoft = FromHex(0x26305A);
	tokens.accentInk = FromHex(0xC5D1FF);
	tokens.onAccent = FromHex(0x111527);
	tokens.bubbleOut = FromHex(0x2A3360);
	tokens.ok = FromHex(0x15332B);
	tokens.okInk = FromHex(0x8BE0CF);
	tokens.warn = FromHex(0x3A2D16);
	tokens.warnInk = FromHex(0xFFD28A);
	tokens.danger = FromHex(0xF97066);
	tokens.bubbleText = tokens.text;
	tokens.bubbleTime = tokens.muted;
	return tokens;
}

} // namespace

double ContrastRatio(const QColor &a, const QColor &b) {
	const auto la = Luminance(a);
	const auto lb = Luminance(b);
	return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

bool IsDarkMode(ThemeMode mode, bool systemDark) {
	switch (mode) {
	case ThemeMode::FollowSystem:
		return systemDark;
	case ThemeMode::Light:
		return false;
	case ThemeMode::Dark:
		return true;
	case ThemeMode::Amoled:
		return true;
	}
	return systemDark;
}

QColor ReadableOnColor(const QColor &fill) {
	const auto white = QColor(255, 255, 255);
	const auto black = QColor(0, 0, 0);
	return (ContrastRatio(white, fill) >= ContrastRatio(black, fill))
		? white
		: black;
}

QColor LerpColor(const QColor &from, const QColor &to, double amount) {
	const auto mix = [amount](int a, int b) {
		const auto value = static_cast<double>(a)
			+ (static_cast<double>(b) - static_cast<double>(a)) * amount;
		return std::clamp(
			static_cast<int>(std::lround(value)),
			0,
			255);
	};
	return QColor(
		mix(from.red(), to.red()),
		mix(from.green(), to.green()),
		mix(from.blue(), to.blue()));
}

ColorTokens TokensFor(ThemePreset preset, ThemeMode mode, bool systemDark) {
	const auto dark = IsDarkMode(mode, systemDark);
	auto tokens = [&]() {
		switch (preset) {
		case ThemePreset::Graphite:
			return dark ? GraphiteDarkTokens() : GraphiteLightTokens();
		case ThemePreset::Warm:
			return dark ? WarmDarkTokens() : WarmLightTokens();
		}
		return dark ? WarmDarkTokens() : WarmLightTokens();
	}();
	if (mode == ThemeMode::Amoled) {
		tokens.bg = FromHex(0x000000);
		tokens.surface = FromHex(0x121214);
		tokens.surface2 = FromHex(0x1C1C20);
		tokens.line = FromHex(0x26262B);
	}
	return tokens;
}

ColorTokens TokensFor(
		ThemePreset preset,
		ThemeMode mode,
		bool systemDark,
		std::optional<QColor> accentColor,
		std::optional<QColor> outgoingBubbleColor,
		std::optional<QColor> messageTextColor,
		std::optional<QColor> messageTimeColor) {
	return WithOverrides(
		TokensFor(preset, mode, systemDark),
		accentColor,
		outgoingBubbleColor,
		IsDarkMode(mode, systemDark),
		messageTextColor,
		messageTimeColor);
}

ColorTokens WithOverrides(
		const ColorTokens &tokens,
		std::optional<QColor> accentColor,
		std::optional<QColor> outgoingBubbleColor,
		bool dark,
		std::optional<QColor> messageTextColor,
		std::optional<QColor> messageTimeColor) {
	auto result = tokens;
	if (accentColor) {
		const auto picked = Opaque(*accentColor);
		const auto soft = LerpColor(tokens.bg, picked, dark ? 0.22 : 0.14);
		result.accent = picked;
		result.onAccent = ReadableOnColor(picked);
		result.accentSoft = soft;
		result.accentInk = ReadableInk(picked, soft, result.text);
		result.bubbleOut = LerpColor(tokens.bg, picked, dark ? 0.28 : 0.20);
	}
	const auto pickedText = messageTextColor
		? std::optional<QColor>(Opaque(*messageTextColor))
		: std::nullopt;
	const auto pickedTime = messageTimeColor
		? std::optional<QColor>(Opaque(*messageTimeColor))
		: std::nullopt;
	if (outgoingBubbleColor) {
		const auto bubble = Opaque(*outgoingBubbleColor);
		const auto textOnBubble = (pickedText
			&& ReadsOnBubbles(*pickedText, bubble, result.surface))
			? *pickedText
			: result.text;
		if (ContrastRatio(textOnBubble, bubble) >= kMinTextContrast) {
			result.bubbleOut = bubble;
		}
	}
	if (pickedText
		&& ReadsOnBubbles(*pickedText, result.bubbleOut, result.surface)) {
		result.bubbleText = *pickedText;
	}
	if (pickedTime
		&& ReadsOnBubbles(*pickedTime, result.bubbleOut, result.surface)) {
		result.bubbleTime = *pickedTime;
	}
	return result;
}

} // namespace Ui::BeyGram
