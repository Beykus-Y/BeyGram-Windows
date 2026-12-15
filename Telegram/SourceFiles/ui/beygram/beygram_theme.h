/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtGui/QColor>

#include <optional>

namespace Ui::BeyGram {

enum class ThemePreset {
	Warm,
	Graphite,
};

enum class ThemeMode {
	FollowSystem,
	Light,
	Dark,
	Amoled,
};

struct ColorTokens {
	QColor bg;
	QColor surface;
	QColor surface2;
	QColor line;
	QColor text;
	QColor muted;
	QColor accent;
	QColor accentSoft;
	QColor accentInk;
	QColor onAccent;
	QColor bubbleOut;
	QColor ok;
	QColor okInk;
	QColor warn;
	QColor warnInk;
	QColor danger;
	QColor bubbleText;
	QColor bubbleTime;
};

inline constexpr double kMinTextContrast = 4.5;
inline constexpr double kMinAccentContrast = 3.0;

[[nodiscard]] double ContrastRatio(const QColor &a, const QColor &b);
[[nodiscard]] bool IsDarkMode(ThemeMode mode, bool systemDark);
[[nodiscard]] ColorTokens TokensFor(
	ThemePreset preset,
	ThemeMode mode,
	bool systemDark);
[[nodiscard]] ColorTokens TokensFor(
	ThemePreset preset,
	ThemeMode mode,
	bool systemDark,
	std::optional<QColor> accentColor,
	std::optional<QColor> outgoingBubbleColor = std::nullopt,
	std::optional<QColor> messageTextColor = std::nullopt,
	std::optional<QColor> messageTimeColor = std::nullopt);
[[nodiscard]] ColorTokens WithOverrides(
	const ColorTokens &tokens,
	std::optional<QColor> accentColor,
	std::optional<QColor> outgoingBubbleColor,
	bool dark,
	std::optional<QColor> messageTextColor = std::nullopt,
	std::optional<QColor> messageTimeColor = std::nullopt);
[[nodiscard]] QColor ReadableOnColor(const QColor &fill);
[[nodiscard]] QColor LerpColor(const QColor &from, const QColor &to, double amount);

} // namespace Ui::BeyGram
