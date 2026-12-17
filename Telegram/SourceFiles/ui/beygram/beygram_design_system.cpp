/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_design_system.h"

#include <rpl/event_stream.h>

#include <algorithm>

namespace Ui::BeyGram {
namespace {

DesignProfile gProfile;
rpl::event_stream<DesignProfile> gProfileChanges;

[[nodiscard]] QString GlassQualityId(GlassQuality quality) {
	switch (quality) {
	case GlassQuality::Auto: return u"auto"_q;
	case GlassQuality::High: return u"high"_q;
	case GlassQuality::Balanced: return u"balanced"_q;
	case GlassQuality::Lite: return u"lite"_q;
	}
	return u"auto"_q;
}

[[nodiscard]] GlassQuality ParseGlassQuality(const QString &id) {
	const auto lower = id.trimmed().toLower();
	if (lower == u"high"_q) return GlassQuality::High;
	if (lower == u"balanced"_q) return GlassQuality::Balanced;
	if (lower == u"lite"_q) return GlassQuality::Lite;
	return GlassQuality::Auto;
}

[[nodiscard]] QString DensityId(DensityMode mode) {
	switch (mode) {
	case DensityMode::Compact: return u"compact"_q;
	case DensityMode::Comfortable: return u"comfortable"_q;
	case DensityMode::Spacious: return u"spacious"_q;
	}
	return u"comfortable"_q;
}

[[nodiscard]] DensityMode ParseDensity(const QString &id) {
	const auto lower = id.trimmed().toLower();
	if (lower == u"compact"_q) return DensityMode::Compact;
	if (lower == u"spacious"_q) return DensityMode::Spacious;
	return DensityMode::Comfortable;
}

[[nodiscard]] QString BubbleShapeId(BubbleShape shape) {
	switch (shape) {
	case BubbleShape::Rounded: return u"rounded"_q;
	case BubbleShape::Classic: return u"classic"_q;
	case BubbleShape::Sharp: return u"sharp"_q;
	case BubbleShape::Pill: return u"pill"_q;
	}
	return u"rounded"_q;
}

[[nodiscard]] BubbleShape ParseBubbleShape(const QString &id) {
	const auto lower = id.trimmed().toLower();
	if (lower == u"classic"_q) return BubbleShape::Classic;
	if (lower == u"sharp"_q) return BubbleShape::Sharp;
	if (lower == u"pill"_q) return BubbleShape::Pill;
	return BubbleShape::Rounded;
}

[[nodiscard]] QString MotionPresetId(MotionPreset preset) {
	switch (preset) {
	case MotionPreset::Full: return u"full"_q;
	case MotionPreset::Reduced: return u"reduced"_q;
	case MotionPreset::Instant: return u"instant"_q;
	}
	return u"full"_q;
}

[[nodiscard]] MotionPreset ParseMotionPreset(const QString &id) {
	const auto lower = id.trimmed().toLower();
	if (lower == u"reduced"_q) return MotionPreset::Reduced;
	if (lower == u"instant"_q) return MotionPreset::Instant;
	return MotionPreset::Full;
}

} // namespace

int DesignTokens::DurationMs(int baseMs) const {
	if (motionScale <= 0.0 || baseMs <= 0) {
		return 0;
	}
	return std::max(1, static_cast<int>(baseMs * motionScale));
}

DesignTokens ResolveDesignTokens(
		const DesignProfile &profile,
		const ColorTokens &colors,
		bool dark,
		bool systemReducedMotion) {
	Q_UNUSED(colors);
	DesignTokens out;
	out.style = profile.style;

	switch (profile.style) {
	case DesignStyle::Default:
		out.panelRadius = 12;
		out.cardRadius = 14;
		out.bubbleRadius = 16;
		out.inputRadius = 18;
		out.chipRadius = 12;
		out.menuRadius = 12;
		out.shadowAlpha = dark ? 44 : 28;
		out.rimAlpha = dark ? 24 : 18;
		break;
	case DesignStyle::Material2:
		out.panelRadius = 6;
		out.cardRadius = 8;
		out.bubbleRadius = 10;
		out.inputRadius = 8;
		out.chipRadius = 6;
		out.menuRadius = 6;
		out.shadowAlpha = dark ? 56 : 38;
		out.rimAlpha = dark ? 28 : 20;
		break;
	case DesignStyle::Material3:
		out.panelRadius = 16;
		out.cardRadius = 20;
		out.bubbleRadius = 20;
		out.inputRadius = 24;
		out.chipRadius = 16;
		out.menuRadius = 16;
		out.shadowAlpha = dark ? 32 : 20;
		out.rimAlpha = dark ? 22 : 14;
		break;
	case DesignStyle::LiquidGlass:
		out.panelRadius = 18;
		out.cardRadius = 20;
		out.bubbleRadius = 18;
		out.inputRadius = 22;
		out.chipRadius = 16;
		out.menuRadius = 18;
		out.usesGlass = true;
		out.usesSpecularRim = true;
		out.shadowAlpha = dark ? 60 : 34;
		out.rimAlpha = dark ? 58 : 84;
		break;
	case DesignStyle::Signature:
		out.panelRadius = 10;
		out.cardRadius = 12;
		out.bubbleRadius = 14;
		out.inputRadius = 14;
		out.chipRadius = 10;
		out.menuRadius = 10;
		out.usesSpecularRim = true;
		out.shadowAlpha = dark ? 24 : 14;
		out.rimAlpha = dark ? 36 : 26;
		break;
	}

	// Bubble shape overrides bubble radius cleanly while keeping style intact.
	switch (profile.bubbleShape) {
	case BubbleShape::Rounded:
		break;
	case BubbleShape::Classic:
		out.bubbleRadius = 12;
		break;
	case BubbleShape::Sharp:
		out.bubbleRadius = 6;
		break;
	case BubbleShape::Pill:
		out.bubbleRadius = 22;
		break;
	}

	// Glass quality resolution.
	if (out.usesGlass) {
		out.effectiveGlass = (profile.glassQuality == GlassQuality::Auto)
			? GlassQuality::Balanced
			: profile.glassQuality;
		switch (out.effectiveGlass) {
		case GlassQuality::High:
			out.usesBlur = true;
			out.glassSurfaceAlpha = dark ? 186 : 208;
			out.glassBlurRadius = 24;
			break;
		case GlassQuality::Balanced:
		case GlassQuality::Auto:
			out.usesBlur = true;
			out.glassSurfaceAlpha = dark ? 204 : 220;
			out.glassBlurRadius = 14;
			break;
		case GlassQuality::Lite:
			out.usesBlur = false;
			out.glassSurfaceAlpha = dark ? 232 : 240;
			out.glassBlurRadius = 0;
			break;
		}
	}

	// Density mode.
	switch (profile.density) {
	case DensityMode::Compact:
		out.chatRowHeight = 56;
		out.chatAvatarSize = 40;
		out.sectionGap = 12;
		break;
	case DensityMode::Comfortable:
		out.chatRowHeight = 64;
		out.chatAvatarSize = 46;
		out.sectionGap = 16;
		break;
	case DensityMode::Spacious:
		out.chatRowHeight = 72;
		out.chatAvatarSize = 52;
		out.sectionGap = 20;
		break;
	}

	// Motion preset.
	if (profile.motion == MotionPreset::Instant) {
		out.motionScale = 0.0;
	} else if (profile.motion == MotionPreset::Reduced || systemReducedMotion) {
		out.motionScale = 0.45;
	} else {
		out.motionScale = 1.0;
	}

	return out;
}

QJsonObject DesignProfileToJson(const DesignProfile &profile) {
	QJsonObject obj;
	obj.insert(u"design_style"_q, DesignStyleId(profile.style));
	obj.insert(u"glass_quality"_q, GlassQualityId(profile.glassQuality));
	obj.insert(u"density"_q, DensityId(profile.density));
	obj.insert(u"bubble_shape"_q, BubbleShapeId(profile.bubbleShape));
	obj.insert(u"motion_preset"_q, MotionPresetId(profile.motion));
	return obj;
}

DesignProfile DesignProfileFromJson(const QJsonObject &json) {
	DesignProfile out;
	out.style = ParseDesignStyle(json.value(u"design_style"_q).toString());
	out.glassQuality = ParseGlassQuality(
		json.value(u"glass_quality"_q).toString());
	out.density = ParseDensity(json.value(u"density"_q).toString());
	out.bubbleShape = ParseBubbleShape(
		json.value(u"bubble_shape"_q).toString());
	out.motion = ParseMotionPreset(
		json.value(u"motion_preset"_q).toString());
	return out;
}

QString DesignStyleId(DesignStyle style) {
	switch (style) {
	case DesignStyle::Default: return u"default"_q;
	case DesignStyle::Material2: return u"material2"_q;
	case DesignStyle::Material3: return u"material3"_q;
	case DesignStyle::LiquidGlass: return u"liquid_glass"_q;
	case DesignStyle::Signature: return u"signature"_q;
	}
	return u"default"_q;
}

DesignStyle ParseDesignStyle(const QString &id) {
	const auto lower = id.trimmed().toLower();
	if (lower == u"material2"_q) return DesignStyle::Material2;
	if (lower == u"material3"_q) return DesignStyle::Material3;
	if (lower == u"liquid_glass"_q || lower == u"liquidglass"_q) {
		return DesignStyle::LiquidGlass;
	}
	if (lower == u"signature"_q) return DesignStyle::Signature;
	return DesignStyle::Default;
}

const DesignProfile &CurrentDesignProfile() {
	return gProfile;
}

void SetCurrentDesignProfile(const DesignProfile &profile) {
	if (gProfile == profile) {
		return;
	}
	gProfile = profile;
	gProfileChanges.fire_copy(gProfile);
}

rpl::producer<DesignProfile> DesignProfileChanges() {
	return gProfileChanges.events();
}

} // namespace Ui::BeyGram
