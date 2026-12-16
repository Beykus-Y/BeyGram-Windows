/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/beygram/beygram_appearance.h"

#include <QtCore/QJsonValue>
#include <QtCore/QString>

#include <algorithm>

namespace Ui::BeyGram {
namespace {

[[nodiscard]] QColor Opaque(QColor color) {
	color.setAlpha(255);
	return color;
}

[[nodiscard]] std::optional<QColor> OpaqueOptional(
		const std::optional<QColor> &color) {
	return color ? std::make_optional(Opaque(*color)) : std::nullopt;
}

[[nodiscard]] bool ReadsOnBubbles(
		const QColor &color,
		const ColorTokens &tokens,
		const QColor &outgoingBubble) {
	return ContrastRatio(color, tokens.surface) >= kMinTextContrast
		&& ContrastRatio(color, outgoingBubble) >= kMinTextContrast;
}

[[nodiscard]] QColor WithAlpha(const QColor &color, int alpha) {
	auto result = color;
	result.setAlpha(alpha);
	return result;
}

[[nodiscard]] std::optional<QColor> ParseColor(const QJsonValue &value) {
	if (!value.isString()) {
		return std::nullopt;
	}
	const auto text = value.toString().trimmed();
	if (text.size() != 7 || text[0] != '#') {
		return std::nullopt;
	}
	auto result = QColor(text);
	if (!result.isValid()) {
		return std::nullopt;
	}
	result.setAlpha(255);
	return result;
}

[[nodiscard]] QJsonValue EncodeColor(const std::optional<QColor> &color) {
	if (!color) {
		return QJsonValue(QJsonValue::Null);
	}
	const auto opaque = Opaque(*color);
	const auto hex = (opaque.red() << 16)
		| (opaque.green() << 8)
		| opaque.blue();
	return QJsonValue(
		QString::number(hex, 16).rightJustified(6, QLatin1Char('0')).prepend(
			QLatin1Char('#')));
}

} // namespace

bool AppearanceOverrides::empty() const {
	return !accentColor
		&& !outgoingBubbleColor
		&& !messageTextColor
		&& !messageTimeColor;
}

ContrastIssues GetContrastIssues(
		const ColorTokens &tokens,
		const std::optional<QColor> &pickedBubbleColor,
		const std::optional<QColor> &pickedMessageText,
		const std::optional<QColor> &pickedMessageTime) {
	auto result = ContrastIssues();
	if (pickedBubbleColor) {
		result.bubbleText = (ContrastRatio(
			tokens.bubbleText,
			Opaque(*pickedBubbleColor)) < kMinTextContrast);
	}
	result.accent = (ContrastRatio(tokens.accent, tokens.bg)
		< kMinAccentContrast);
	const auto pickedText = OpaqueOptional(pickedMessageText);
	const auto pickedTime = OpaqueOptional(pickedMessageTime);
	result.messageColour = (pickedText
			&& !ReadsOnBubbles(*pickedText, tokens, tokens.bubbleOut))
		|| (pickedTime
			&& !ReadsOnBubbles(*pickedTime, tokens, tokens.bubbleOut));
	return result;
}

std::vector<QColor> AccentChoices() {
	return {
		QColor(0x6A4FDC),
		QColor(0x3B5BDB),
		QColor(0x1C7ED6),
		QColor(0x0F9D8A),
		QColor(0x2F9E44),
		QColor(0xE8890C),
		QColor(0xD6336C),
		QColor(0xC2410C),
	};
}

std::vector<QColor> BubbleChoices() {
	return {
		QColor(0xE6DEFD),
		QColor(0xDCE4F8),
		QColor(0xD3EFFA),
		QColor(0xD5F2E6),
		QColor(0xDDF3C9),
		QColor(0xFFE8C2),
		QColor(0xFAD9E6),
		QColor(0x2E2952),
		QColor(0x42182C),
	};
}

std::vector<QColor> TextChoices(bool dark) {
	return dark
		? std::vector<QColor>{
			QColor(0xFFFFFF),
			QColor(0xCFC4FF),
		}
		: std::vector<QColor>{
			QColor(0x1A1714),
			QColor(0x4B33B5),
		};
}

std::vector<QColor> TimeChoices(bool dark) {
	return dark
		? std::vector<QColor>{
			QColor(0xC9C2BB),
			QColor(0xCFC4FF),
			QColor(0xFFFFFF),
		}
		: std::vector<QColor>{
			QColor(0x67625B),
			QColor(0x4B33B5),
			QColor(0x1A1714),
		};
}

QJsonObject ToJson(const AppearanceOverrides &overrides) {
	auto result = QJsonObject();
	result.insert("accent_color", EncodeColor(overrides.accentColor));
	result.insert(
		"outgoing_bubble_color",
		EncodeColor(overrides.outgoingBubbleColor));
	result.insert(
		"message_text_color",
		EncodeColor(overrides.messageTextColor));
	result.insert(
		"message_time_color",
		EncodeColor(overrides.messageTimeColor));
	return result;
}

AppearanceOverrides FromJson(const QJsonObject &json) {
	return {
		.accentColor = ParseColor(json.value("accent_color")),
		.outgoingBubbleColor = ParseColor(
			json.value("outgoing_bubble_color")),
		.messageTextColor = ParseColor(json.value("message_text_color")),
		.messageTimeColor = ParseColor(json.value("message_time_color")),
	};
}

std::vector<PaletteColor> OverridePaletteColors(const ColorTokens &tokens) {
	const auto accent = tokens.accent;
	const auto accentSoft = tokens.accentSoft;
	const auto accentInk = tokens.accentInk;
	const auto onAccent = tokens.onAccent;
	const auto text = tokens.text;
	const auto muted = tokens.muted;
	const auto bubbleOut = tokens.bubbleOut;
	const auto bubbleText = tokens.bubbleText;
	const auto bubbleTime = tokens.bubbleTime;
	const auto bubbleOutSelected = LerpColor(bubbleOut, accentSoft, 0.5);
	const auto accentHover = LerpColor(accent, tokens.surface, 0.12);
	const auto accentRipple = LerpColor(accent, tokens.surface, 0.24);
	const auto fileOutBg = accentInk;
	const auto fileOutBgSelected = LerpColor(accentInk, accentSoft, 0.35);

	auto result = std::vector<PaletteColor>();
	const auto put = [&](QByteArray key, const QColor &color) {
		result.push_back({ std::move(key), Opaque(color) });
	};

	// Accent and its derived roles.
	put("windowBgActive", accent);
	put("activeButtonBg", accent);
	put("activeButtonBgOver", accentHover);
	put("activeButtonBgRipple", accentRipple);
	put("historySendIconFg", accent);
	put("historySendIconFgOver", accent);
	put("historyOutIconFg", accent);
	put("historyOutIconFgSelected", accent);
	put("msgInReplyBarColor", accent);
	put("msgInReplyBarSelColor", accent);
	put("msgOutReplyBarColor", accent);
	put("msgOutReplyBarSelColor", accent);
	put("msgImgReplyBarColor", accent);
	put("dialogsUnreadBg", accent);
	put("dialogsUnreadBgOver", accent);
	put("dialogsUnreadBgActive", accent);
	put("sideBarBadgeBg", accent);
	put("sideBarBadgeBgActive", accent);
	put("sideBarBadgeBgMutedActive", accent);
	put("dialogsVerifiedIconBg", accent);
	put("dialogsVerifiedIconBgOver", accent);
	put("dialogsVerifiedIconBgActive", accent);
	put("activeLineFg", accent);
	put("filterInputBorderFg", accent);
	put("sliderBgActive", accent);
	put("historyReplyIconFg", accent);
	put("msgFileInBg", accent);
	put("msgFileInBgOver", accentHover);
	put("msgFileInBgSelected", accent);
	put("msgWaveformInActive", accent);
	put("msgWaveformInActiveSelected", accent);
	put("msgWaveformOutActive", accent);
	put("msgWaveformOutActiveSelected", accent);
	put("msgSelectOverlay", WithAlpha(accent, 0x4c));
	put("msgStickerOverlay", WithAlpha(accent, 0x7f));
	put("profileAdminStartFg", accent);
	put("mediaPlayerActiveFg", accent);
	put("notificationSampleUserpicFg", accent);

	put("windowFgActive", onAccent);
	put("activeButtonFg", onAccent);
	put("activeButtonFgOver", onAccent);
	put("activeButtonSecondaryFg", onAccent);
	put("activeButtonSecondaryFgOver", onAccent);
	put("dialogsUnreadFg", onAccent);
	put("dialogsUnreadFgOver", onAccent);
	put("dialogsUnreadFgActive", onAccent);
	put("dialogsVerifiedIconFg", onAccent);
	put("dialogsVerifiedIconFgOver", onAccent);
	put("dialogsVerifiedIconFgActive", onAccent);
	put("profileVerifiedCheckFg", onAccent);
	put("overviewCheckFgActive", onAccent);
	put("mainMenuCloudFg", onAccent);
	put("sideBarBadgeFg", onAccent);
	put("premiumButtonFg", onAccent);

	put("windowActiveTextFg", accentInk);
	put("lightButtonFg", accentInk);
	put("lightButtonFgOver", accentInk);
	put("dialogsTextFgService", accentInk);
	put("dialogsTextFgServiceOver", accentInk);
	put("dialogsTextFgServiceActive", accentInk);
	put("historyLinkInFg", accentInk);
	put("historyLinkInFgSelected", accentInk);
	put("historyLinkOutFg", accentInk);
	put("historyLinkOutFgSelected", accentInk);
	put("msgInServiceFg", accentInk);
	put("msgInServiceFgSelected", accentInk);
	put("msgOutServiceFg", accentInk);
	put("msgOutServiceFgSelected", accentInk);
	put("msgInMonoFg", accentInk);
	put("msgInMonoFgSelected", accentInk);
	put("msgOutMonoFg", accentInk);
	put("msgOutMonoFgSelected", accentInk);
	put("msgFileThumbLinkInFg", accentInk);
	put("msgFileThumbLinkInFgSelected", accentInk);
	put("msgFileThumbLinkOutFg", accentInk);
	put("msgFileThumbLinkOutFgSelected", accentInk);
	put("sideBarTextFgActive", accentInk);
	put("sideBarIconFgActive", accentInk);
	put("historyUnreadBarFg", accentInk);
	put("contactsStatusFgOnline", accentInk);

	// Soft accent surfaces and selected rows.
	put("dialogsBgActive", accentSoft);
	put("msgInBgSelected", accentSoft);
	put("msgServiceBgSelected", accentSoft);
	put("callBarBg", accentSoft);
	put("sideBarBgActive", accentSoft);
	put("walletTopBg", accentSoft);
	put("mainMenuCoverBg", accentSoft);
	put("dialogsNameFgActive", text);
	put("dialogsChatIconFgActive", text);
	put("dialogsTextFgActive", text);
	put("dialogsDateFgActive", muted);
	put("dialogsUnreadBgMutedActive", muted);

	// Outgoing bubble and its selection.
	put("msgOutBg", bubbleOut);
	put("msgOutBgSelected", bubbleOutSelected);
	put("historyFileOutIconFg", bubbleOut);
	put("historyFileOutRadialFg", bubbleOut);
	put("historyFileOutIconFgSelected", bubbleOutSelected);
	put("historyFileOutRadialFgSelected", bubbleOutSelected);
	put("msgFileOutBg", fileOutBg);
	put("msgFileOutBgSelected", fileOutBgSelected);

	// Message text, file names and links inside bubbles.
	put("historyTextInFg", bubbleText);
	put("historyTextInFgSelected", bubbleText);
	put("historyTextOutFg", bubbleText);
	put("historyTextOutFgSelected", bubbleText);
	put("historyFileNameInFg", bubbleText);
	put("historyFileNameInFgSelected", bubbleText);
	put("historyFileNameOutFg", bubbleText);
	put("historyFileNameOutFgSelected", bubbleText);
	put("historyComposeAreaFg", bubbleText);

	// Timestamps and media status in bubbles.
	put("msgInDateFg", bubbleTime);
	put("msgInDateFgSelected", bubbleTime);
	put("msgOutDateFg", bubbleTime);
	put("msgOutDateFgSelected", bubbleTime);
	put("mediaInFg", bubbleTime);
	put("mediaInFgSelected", bubbleTime);
	put("mediaOutFg", bubbleTime);
	put("mediaOutFgSelected", bubbleTime);

	return result;
}

} // namespace Ui::BeyGram
