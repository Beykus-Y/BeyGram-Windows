/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "settings/sections/settings_beygram_appearance.h"

#include "core/application.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
#include "ui/beygram/beygram_chat_appearance.h"
#include "ui/beygram/beygram_design_system.h"
#include "ui/beygram/beygram_glass.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace Settings {
namespace {

using namespace Builder;
using namespace Ui::BeyGram;

[[nodiscard]] QString AppearanceJsonPath() {
	return cWorkingDir() + u"tdata/beygram-appearance.json"_q;
}

[[nodiscard]] QJsonObject ReadAppearanceRoot() {
	QFile file(AppearanceJsonPath());
	if (!file.open(QIODevice::ReadOnly)) {
		return {};
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	return doc.isObject() ? doc.object() : QJsonObject();
}

void SaveDesignProfile(const DesignProfile &profile) {
	SetCurrentDesignProfile(profile);
	auto root = ReadAppearanceRoot();
	const auto encoded = DesignProfileToJson(profile);
	for (auto it = encoded.begin(); it != encoded.end(); ++it) {
		root.insert(it.key(), it.value());
	}
	QDir().mkpath(cWorkingDir() + u"tdata"_q);
	QFile file(AppearanceJsonPath());
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}
}

class BeyGramAppearance final : public Section<BeyGramAppearance> {
public:
	BeyGramAppearance(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent(not_null<Window::SessionController*> controller);

};

const auto kMeta = BuildHelper({
	.id = BeyGramAppearance::Id(),
	.parentId = MainId(),
	.title = &tr::lng_beygram_design_title,
	.icon = &st::menuIconPalette,
}, [](SectionBuilder &builder) {
	Q_UNUSED(builder);
});

BeyGramAppearance::BeyGramAppearance(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent(controller);
}

rpl::producer<QString> BeyGramAppearance::title() {
	return tr::lng_beygram_design_title();
}

void BeyGramAppearance::setupContent(
		not_null<Window::SessionController*> controller) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	const auto loaded = DesignProfileFromJson(ReadAppearanceRoot());
	SetCurrentDesignProfile(loaded);

	const auto state = std::make_shared<DesignProfile>(loaded);

	const auto preview = content->add(
		object_ptr<BeyGramChatPreviewWidget>(content),
		st::settingsSendTypePadding);
	preview->setProfile(*state);

	Ui::AddSubsectionTitle(content, tr::lng_beygram_design_style());
	const auto styleGroup = std::make_shared<Ui::RadioenumGroup<DesignStyle>>(
		state->style);
	const auto addStyle = [&](DesignStyle value, const QString &label) {
		content->add(
			object_ptr<Ui::Radioenum<DesignStyle>>(
				content,
				styleGroup,
				value,
				label,
				st::settingsSendType),
			st::settingsSendTypePadding);
	};
	addStyle(DesignStyle::Default, tr::lng_beygram_design_style_default(tr::now));
	addStyle(DesignStyle::Material2, tr::lng_beygram_design_style_m2(tr::now));
	addStyle(DesignStyle::Material3, tr::lng_beygram_design_style_m3(tr::now));
	addStyle(DesignStyle::LiquidGlass, tr::lng_beygram_design_style_glass(tr::now));
	addStyle(DesignStyle::Signature, tr::lng_beygram_design_style_signature(tr::now));

	styleGroup->setChangedCallback([=](DesignStyle value) {
		state->style = value;
		preview->setProfile(*state);
		SaveDesignProfile(*state);
		const auto win = controller->window().widget();
		const auto dark = (st::windowBg->c.lightness() < 128);
		ApplyWindowBackdrop(win.get(), state->style, state->glassQuality, dark);
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_design_glass_quality());
	const auto glassGroup = std::make_shared<Ui::RadioenumGroup<GlassQuality>>(
		state->glassQuality);
	const auto addGlass = [&](GlassQuality value, const QString &label) {
		content->add(
			object_ptr<Ui::Radioenum<GlassQuality>>(
				content,
				glassGroup,
				value,
				label,
				st::settingsSendType),
			st::settingsSendTypePadding);
	};
	addGlass(GlassQuality::Auto, tr::lng_beygram_design_glass_auto(tr::now));
	addGlass(GlassQuality::High, tr::lng_beygram_design_glass_high(tr::now));
	addGlass(GlassQuality::Balanced, tr::lng_beygram_design_glass_balanced(tr::now));
	addGlass(GlassQuality::Lite, tr::lng_beygram_design_glass_lite(tr::now));
	glassGroup->setChangedCallback([=](GlassQuality value) {
		state->glassQuality = value;
		preview->setProfile(*state);
		SaveDesignProfile(*state);
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_design_density());
	const auto densityGroup = std::make_shared<Ui::RadioenumGroup<DensityMode>>(
		state->density);
	const auto addDensity = [&](DensityMode value, const QString &label) {
		content->add(
			object_ptr<Ui::Radioenum<DensityMode>>(
				content,
				densityGroup,
				value,
				label,
				st::settingsSendType),
			st::settingsSendTypePadding);
	};
	addDensity(DensityMode::Compact, tr::lng_beygram_design_density_compact(tr::now));
	addDensity(DensityMode::Comfortable, tr::lng_beygram_design_density_comfortable(tr::now));
	addDensity(DensityMode::Spacious, tr::lng_beygram_design_density_spacious(tr::now));
	densityGroup->setChangedCallback([=](DensityMode value) {
		state->density = value;
		preview->setProfile(*state);
		SaveDesignProfile(*state);
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_design_motion());
	const auto motionGroup = std::make_shared<Ui::RadioenumGroup<MotionPreset>>(
		state->motion);
	const auto addMotion = [&](MotionPreset value, const QString &label) {
		content->add(
			object_ptr<Ui::Radioenum<MotionPreset>>(
				content,
				motionGroup,
				value,
				label,
				st::settingsSendType),
			st::settingsSendTypePadding);
	};
	addMotion(MotionPreset::Full, tr::lng_beygram_design_motion_full(tr::now));
	addMotion(MotionPreset::Reduced, tr::lng_beygram_design_motion_reduced(tr::now));
	addMotion(MotionPreset::Instant, tr::lng_beygram_design_motion_instant(tr::now));
	motionGroup->setChangedCallback([=](MotionPreset value) {
		state->motion = value;
		preview->setProfile(*state);
		SaveDesignProfile(*state);
	});

	Ui::ResizeFitChild(this, content);
}

} // namespace

Type BeyGramAppearanceId() {
	return BeyGramAppearance::Id();
}

namespace Builder {

SectionBuildMethod BeyGramAppearanceSection = kMeta.build;

} // namespace Builder
} // namespace Settings
