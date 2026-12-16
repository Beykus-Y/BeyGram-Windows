/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_theme.h"

#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtGui/QColor>

#include <optional>
#include <vector>

namespace Ui::BeyGram {

// Ported from BeyGram Android Appearance -> Custom colours
// (appearance/data + ui/screens/theme/AppearanceCustomColorsScreen.kt).
struct AppearanceOverrides {
	std::optional<QColor> accentColor;
	std::optional<QColor> outgoingBubbleColor;
	std::optional<QColor> messageTextColor;
	std::optional<QColor> messageTimeColor;

	[[nodiscard]] bool empty() const;
	friend bool operator==(
		const AppearanceOverrides &,
		const AppearanceOverrides &) = default;
};

struct ContrastIssues {
	bool bubbleText = false;
	bool accent = false;
	bool messageColour = false;

	[[nodiscard]] bool blocking() const {
		return bubbleText || messageColour;
	}
	[[nodiscard]] bool any() const {
		return blocking() || accent;
	}
};

[[nodiscard]] ContrastIssues GetContrastIssues(
	const ColorTokens &tokens,
	const std::optional<QColor> &pickedBubbleColor,
	const std::optional<QColor> &pickedMessageText = std::nullopt,
	const std::optional<QColor> &pickedMessageTime = std::nullopt);

// Swatches offered by the Android custom colours page.
[[nodiscard]] std::vector<QColor> AccentChoices();
[[nodiscard]] std::vector<QColor> BubbleChoices();
[[nodiscard]] std::vector<QColor> TextChoices(bool dark);
[[nodiscard]] std::vector<QColor> TimeChoices(bool dark);

// Sidecar persistence: JSON object of optional "#rrggbb" strings.
[[nodiscard]] QJsonObject ToJson(const AppearanceOverrides &overrides);
[[nodiscard]] AppearanceOverrides FromJson(const QJsonObject &json);

struct PaletteColor {
	QByteArray key;
	QColor color;
};

// Translates resolved BeyGram tokens (after WithOverrides) into the desktop
// palette roles that carry the accent, outgoing bubble, message text and
// message time. The caller applies these keys over an embedded theme palette.
[[nodiscard]] std::vector<PaletteColor> OverridePaletteColors(
	const ColorTokens &resolved);

} // namespace Ui::BeyGram
