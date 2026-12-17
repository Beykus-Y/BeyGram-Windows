/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_theme.h"

#include <QtCore/QJsonObject>
#include <QtCore/QString>
#include <rpl/producer.h>

namespace Ui::BeyGram {

enum class DesignStyle {
	Default,
	Material2,
	Material3,
	LiquidGlass,
	Signature,
};

enum class GlassQuality {
	Auto,
	High,
	Balanced,
	Lite,
};

enum class DensityMode {
	Compact,
	Comfortable,
	Spacious,
};

enum class BubbleShape {
	Rounded,
	Classic,
	Sharp,
	Pill,
};

enum class MotionPreset {
	Full,
	Reduced,
	Instant,
};

struct DesignProfile {
	DesignStyle style = DesignStyle::Default;
	GlassQuality glassQuality = GlassQuality::Auto;
	DensityMode density = DensityMode::Comfortable;
	BubbleShape bubbleShape = BubbleShape::Rounded;
	MotionPreset motion = MotionPreset::Full;

	friend bool operator==(
		const DesignProfile &,
		const DesignProfile &) = default;
};

struct DesignTokens {
	DesignStyle style = DesignStyle::Default;
	GlassQuality effectiveGlass = GlassQuality::Lite;
	bool usesGlass = false;
	bool usesBlur = false;
	bool usesSpecularRim = false;

	int panelRadius = 12;
	int cardRadius = 14;
	int bubbleRadius = 16;
	int inputRadius = 18;
	int chipRadius = 12;
	int menuRadius = 12;
	int avatarRadius = 24;

	int hairlineWidth = 1;
	int glassSurfaceAlpha = 255;
	int glassBlurRadius = 0;
	int rimAlpha = 28;
	int shadowAlpha = 36;

	int chatRowHeight = 64;
	int chatAvatarSize = 46;
	int sectionGap = 16;

	double motionScale = 1.0;

	[[nodiscard]] int DurationMs(int baseMs) const;
};

[[nodiscard]] DesignTokens ResolveDesignTokens(
	const DesignProfile &profile,
	const ColorTokens &colors,
	bool dark,
	bool systemReducedMotion = false);

[[nodiscard]] QJsonObject DesignProfileToJson(const DesignProfile &profile);
[[nodiscard]] DesignProfile DesignProfileFromJson(const QJsonObject &json);

[[nodiscard]] QString DesignStyleId(DesignStyle style);
[[nodiscard]] DesignStyle ParseDesignStyle(const QString &id);

[[nodiscard]] const DesignProfile &CurrentDesignProfile();
void SetCurrentDesignProfile(const DesignProfile &profile);
[[nodiscard]] rpl::producer<DesignProfile> DesignProfileChanges();

} // namespace Ui::BeyGram
