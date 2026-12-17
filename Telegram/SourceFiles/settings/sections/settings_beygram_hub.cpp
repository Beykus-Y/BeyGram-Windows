/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "settings/sections/settings_beygram_hub.h"

#include "beygram/camera/bg_camera_dialog.h"
#include "beygram/camera/bg_camera_manager.h"
#include "beygram/features/beygram_diagnostics.h"
#include "beygram/features/beygram_stealth.h"
#include "beygram/features/beygram_triggers.h"
#include "beygram/music/beygram_music_service.h"
#include "core/application.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_beygram_appearance.h"
#include "settings/sections/settings_beygram_network.h"
#include "settings/sections/settings_dictation.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace Settings {
namespace {

using namespace Builder;
using namespace BeyGram::Features;

class BeyGramHub final : public Section<BeyGramHub> {
public:
	BeyGramHub(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent(not_null<Window::SessionController*> controller);

};

const auto kMeta = BuildHelper({
	.id = BeyGramHub::Id(),
	.parentId = MainId(),
	.title = &tr::lng_beygram_features_hub_title,
	.icon = &st::menuIconSettings,
}, [](SectionBuilder &builder) {
	Q_UNUSED(builder);
});

BeyGramHub::BeyGramHub(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent(controller);
}

rpl::producer<QString> BeyGramHub::title() {
	return tr::lng_beygram_features_hub_title();
}

void BeyGramHub::setupContent(
		not_null<Window::SessionController*> controller) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	const auto tdataDir = cWorkingDir() + u"tdata"_q;
	StealthManager::Instance().load(tdataDir);
	TriggerWordsEngine::Instance().load(tdataDir);

	Ui::AddSubsectionTitle(content, tr::lng_beygram_features_core_sections());
	AddButtonWithIcon(
		content,
		tr::lng_beygram_design_title(),
		st::settingsButton,
		{ &st::menuIconPalette }
	)->setClickedCallback([=] {
		controller->showSettings(BeyGramAppearanceId());
	});
	AddButtonWithIcon(
		content,
		tr::lng_beygram_network_title(),
		st::settingsButton,
		{ &st::menuIconNetwork }
	)->setClickedCallback([=] {
		controller->showSettings(BeyGramNetworkId());
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_features_stealth_title());

	const auto policy = std::make_shared<StealthPolicy>(
		StealthManager::Instance().policy());
	const auto saveStealth = [=] {
		StealthManager::Instance().setPolicy(*policy);
		StealthManager::Instance().save(tdataDir);
	};

	const auto addToggle = [&](
			const QString &label,
			bool initial,
			auto applyFn) {
		const auto cb = content->add(
			object_ptr<Ui::Checkbox>(
				content,
				label,
				initial,
				st::defaultBoxCheckbox),
			st::settingsSendTypePadding);
		cb->checkedChanges(
		) | rpl::on_next([=](bool checked) {
			applyFn(checked);
			saveStealth();
		}, cb->lifetime());
	};

	addToggle(
		tr::lng_beygram_features_stealth_enable(tr::now),
		policy->enabled,
		[=](bool v) { policy->enabled = v; });
	addToggle(
		tr::lng_beygram_features_stealth_read(tr::now),
		policy->hideReadReceipts,
		[=](bool v) { policy->hideReadReceipts = v; });
	addToggle(
		tr::lng_beygram_features_stealth_typing(tr::now),
		policy->hideTypingAndUpload,
		[=](bool v) { policy->hideTypingAndUpload = v; });
	addToggle(
		tr::lng_beygram_features_stealth_ghost(tr::now),
		policy->ghostOnlineMode,
		[=](bool v) { policy->ghostOnlineMode = v; });

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_features_triggers_title());

	const auto triggerInput = content->add(
		object_ptr<Ui::InputField>(
			content,
			st::defaultInputField,
			tr::lng_beygram_features_trigger_placeholder()),
		st::settingsSendTypePadding);
	AddButtonWithIcon(
		content,
		tr::lng_beygram_features_trigger_add(),
		st::settingsButton
	)->setClickedCallback([=] {
		const auto text = triggerInput->getLastText().trimmed();
		if (!text.isEmpty()) {
			TriggerWordsEngine::Instance().addRule({ text, false, false, true });
			TriggerWordsEngine::Instance().save(tdataDir);
			triggerInput->setText(QString());
		}
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, tr::lng_beygram_features_experimental());

	addToggle(
		tr::lng_beygram_features_bg_speech(tr::now),
		policy->experimentalBgSpeech,
		[=](bool v) { policy->experimentalBgSpeech = v; });
	addToggle(
		tr::lng_beygram_features_bg_camera2(tr::now),
		policy->experimentalBgCamera2,
		[=](bool v) { policy->experimentalBgCamera2 = v; });

	addToggle(
		tr::lng_beygram_features_duck_music(tr::now),
		BeyGram::Music::BeyGramMusicService::Instance().model().bgMix().duckOnVoiceOrVideoCapture,
		[=](bool v) {
			auto &model = BeyGram::Music::BeyGramMusicService::Instance().model();
			auto mix = model.bgMix();
			mix.duckOnVoiceOrVideoCapture = v;
			model.setBgMix(mix);
			BeyGram::Music::BeyGramMusicService::Instance().audio().setBgMix(mix);
		});

	const auto videoCount = BeyGram::Camera::BgCameraManager::Instance()
		.enumerateVideoDevices()
		.size();
	content->add(
		object_ptr<Ui::FlatLabel>(
			content,
			u"Camera devices: %1 | Speech: built-in Telegram Dictation"_q
				.arg(videoCount),
			st::defaultSubsectionTitle),
		st::settingsSendTypePadding);

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);
	AddButtonWithIcon(
		content,
		tr::lng_beygram_camera_title(),
		st::settingsButton
	)->setClickedCallback([=] {
		auto *dlg = new BeyGram::Camera::BgCameraDialog(
			tdataDir + u"/video_notes"_q,
			content);
		dlg->setAttribute(Qt::WA_DeleteOnClose, true);
		dlg->show();
	});

	AddButtonWithIcon(
		content,
		tr::lng_beygram_features_bg_speech(),
		st::settingsButton
	)->setClickedCallback([=] {
		controller->show(Box(Settings::DictationBox, controller->uiShow()));
	});

	AddButtonWithIcon(
		content,
		tr::lng_beygram_features_copy_diagnostics(),
		st::settingsButton
	)->setClickedCallback([=] {
		QGuiApplication::clipboard()->setText(
			BuildSanitizedDiagnosticsReport());
	});

	Ui::ResizeFitChild(this, content);
}

} // namespace

Type BeyGramHubId() {
	return BeyGramHub::Id();
}

namespace Builder {

SectionBuildMethod BeyGramHubSection = kMeta.build;

} // namespace Builder
} // namespace Settings
