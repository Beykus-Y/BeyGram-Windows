/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "ui/beygram/beygram_chat_appearance.h"

#include "ui/beygram/beygram_glass.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <algorithm>

namespace Ui::BeyGram {

ChatAppearanceStore &ChatAppearanceStore::Instance() {
	static ChatAppearanceStore instance;
	return instance;
}

void ChatAppearanceStore::load(const QString &tdataDir) {
	if (tdataDir.isEmpty()) {
		return;
	}
	QFile file(QDir(tdataDir).filePath(u"beygram-chat-appearance.json"_q));
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto root = QJsonDocument::fromJson(file.readAll()).object();
	_overrides.clear();
	for (auto it = root.begin(); it != root.end(); ++it) {
		bool ok = false;
		const auto peerId = it.key().toULongLong(&ok);
		if (!ok || !it.value().isObject()) {
			continue;
		}
		const auto o = it.value().toObject();
		ChatAppearanceOverride item;
		if (o.contains(u"bubble_shape"_q)) {
			item.bubbleShape = static_cast<BubbleShape>(
				o.value(u"bubble_shape"_q).toInt());
		}
		if (o.contains(u"accent"_q)) {
			const auto c = QColor(o.value(u"accent"_q).toString());
			if (c.isValid()) {
				item.accentColor = c;
			}
		}
		item.bubbleOpacity = std::clamp(
			o.value(u"bubble_opacity"_q).toDouble(1.0),
			0.5,
			1.0);
		item.wallpaperDim = std::clamp(
			o.value(u"wallpaper_dim"_q).toDouble(0.0),
			0.0,
			0.7);
		item.wallpaperBlur = std::clamp(
			o.value(u"wallpaper_blur"_q).toInt(0),
			0,
			24);
		item.dynamicShaderWallpaper = o.value(u"dynamic_shader"_q).toBool(false);
		_overrides.insert(peerId, item);
	}
}

void ChatAppearanceStore::save(const QString &tdataDir) const {
	if (tdataDir.isEmpty()) {
		return;
	}
	QDir().mkpath(tdataDir);
	QJsonObject root;
	for (auto it = _overrides.begin(); it != _overrides.end(); ++it) {
		const auto &v = it.value();
		QJsonObject o;
		if (v.bubbleShape) {
			o.insert(u"bubble_shape"_q, static_cast<int>(*v.bubbleShape));
		}
		if (v.accentColor) {
			o.insert(u"accent"_q, v.accentColor->name(QColor::HexRgb));
		}
		o.insert(u"bubble_opacity"_q, v.bubbleOpacity);
		o.insert(u"wallpaper_dim"_q, v.wallpaperDim);
		o.insert(u"wallpaper_blur"_q, v.wallpaperBlur);
		o.insert(u"dynamic_shader"_q, v.dynamicShaderWallpaper);
		root.insert(QString::number(it.key()), o);
	}
	QFile file(QDir(tdataDir).filePath(u"beygram-chat-appearance.json"_q));
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

ChatAppearanceOverride ChatAppearanceStore::forPeer(uint64_t peerId) const {
	return _overrides.value(peerId);
}

void ChatAppearanceStore::setForPeer(
		uint64_t peerId,
		const ChatAppearanceOverride &override) {
	_overrides.insert(peerId, override);
}

void ChatAppearanceStore::clearForPeer(uint64_t peerId) {
	_overrides.remove(peerId);
}

BeyGramChatPreviewWidget::BeyGramChatPreviewWidget(QWidget *parent)
: Ui::RpWidget(parent)
, _profile(CurrentDesignProfile()) {
	setMinimumHeight(148);
	resize(width(), 148);
}

void BeyGramChatPreviewWidget::setProfile(const DesignProfile &profile) {
	_profile = profile;
	update();
}

void BeyGramChatPreviewWidget::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const auto colors = TokensFor(ThemePreset::Warm, ThemeMode::Dark, true);
	const auto tokens = ResolveDesignTokens(_profile, colors, true);
	const auto area = rect().adjusted(8, 4, -8, -4);

	QPainterPath clip;
	clip.addRoundedRect(area, tokens.cardRadius, tokens.cardRadius);
	p.setClipPath(clip);
	PaintAmbientBackdrop(p, area, colors, 0.8, true);

	// Incoming bubble
	const auto inRect = QRect(area.left() + 14, area.top() + 16, 190, 44);
	p.setPen(Qt::NoPen);
	p.setBrush(colors.surface);
	p.drawRoundedRect(inRect, tokens.bubbleRadius, tokens.bubbleRadius);
	p.setPen(colors.text);
	p.drawText(inRect.adjusted(12, 0, -12, 0), Qt::AlignVCenter, u"BeyGram 2.0 Preview"_q);

	// Outgoing bubble with reply bar
	const auto outRect = QRect(area.right() - 210, area.top() + 72, 196, 52);
	p.setPen(Qt::NoPen);
	p.setBrush(colors.bubbleOut);
	p.drawRoundedRect(outRect, tokens.bubbleRadius, tokens.bubbleRadius);
	p.setBrush(colors.accent);
	p.drawRoundedRect(QRect(outRect.left() + 10, outRect.top() + 10, 3, 32), 1, 1);
	p.setPen(colors.bubbleText);
	p.drawText(outRect.adjusted(20, 0, -12, 0), Qt::AlignVCenter, DesignStyleId(_profile.style));
}

} // namespace Ui::BeyGram
