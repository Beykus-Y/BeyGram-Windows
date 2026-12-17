/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#pragma once

#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_theme.h"
#include "ui/rp_widget.h"

#include <QtCore/QHash>
#include <QtCore/QString>
#include <QtGui/QColor>

#include <cstdint>
#include <optional>

namespace Ui::BeyGram {

struct ChatAppearanceOverride {
	std::optional<BubbleShape> bubbleShape;
	std::optional<QColor> accentColor;
	double bubbleOpacity = 1.0; // 0.5 .. 1.0
	double wallpaperDim = 0.0;  // 0.0 .. 0.7
	int wallpaperBlur = 0;      // 0 .. 24
	bool dynamicShaderWallpaper = false;
};

class ChatAppearanceStore final {
public:
	static ChatAppearanceStore &Instance();

	void load(const QString &tdataDir);
	void save(const QString &tdataDir) const;

	[[nodiscard]] ChatAppearanceOverride forPeer(uint64_t peerId) const;
	void setForPeer(uint64_t peerId, const ChatAppearanceOverride &override);
	void clearForPeer(uint64_t peerId);

private:
	ChatAppearanceStore() = default;

	QHash<uint64_t, ChatAppearanceOverride> _overrides;

};

// Live interactive preview widget showing incoming/outgoing bubbles, reply bar,
// timestamp, and active Design System v2 / Ambient Shader backdrop.
class BeyGramChatPreviewWidget final : public Ui::RpWidget {
public:
	explicit BeyGramChatPreviewWidget(QWidget *parent = nullptr);

	void setProfile(const DesignProfile &profile);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	DesignProfile _profile;

};

} // namespace Ui::BeyGram
