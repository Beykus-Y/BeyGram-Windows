/*
This file is part of BeyGram Desktop,
an unofficial Telegram Desktop based client.

For license and copyright information please follow this link:
https://github.com/Beykus-Y/BeyGram-Windows/blob/DEV/LEGAL
*/
#include "settings/sections/settings_beygram_network.h"

#include "beygram/network/mihomo_manager.h"
#include "core/application.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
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
using namespace BeyGram::Network;

[[nodiscard]] QString StateLabel(NetworkState state) {
	switch (state) {
	case NetworkState::Disconnected: return tr::lng_beygram_network_status_disconnected(tr::now);
	case NetworkState::Connecting: return tr::lng_beygram_network_status_connecting(tr::now);
	case NetworkState::Connected: return tr::lng_beygram_network_status_connected(tr::now);
	case NetworkState::Error: return tr::lng_beygram_network_status_error(tr::now);
	}
	return QString();
}

class BeyGramNetwork final : public Section<BeyGramNetwork> {
public:
	BeyGramNetwork(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent(not_null<Window::SessionController*> controller);

};

const auto kMeta = BuildHelper({
	.id = BeyGramNetwork::Id(),
	.parentId = MainId(),
	.title = &tr::lng_beygram_network_title,
	.icon = &st::menuIconNetwork,
}, [](SectionBuilder &builder) {
	Q_UNUSED(builder);
});

BeyGramNetwork::BeyGramNetwork(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent(controller);
}

rpl::producer<QString> BeyGramNetwork::title() {
	return tr::lng_beygram_network_title();
}

void BeyGramNetwork::setupContent(
		not_null<Window::SessionController*> controller) {
	Q_UNUSED(controller);
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	const auto manager = &MihomoManager::Instance();
	manager->setDataDir(cWorkingDir() + u"tdata"_q);
	manager->loadSettings();

	Ui::AddSubsectionTitle(content, tr::lng_beygram_network_core_section());
	const auto statusLabel = content->add(
		object_ptr<Ui::FlatLabel>(
			content,
			StateLabel(manager->state()),
			st::defaultSubsectionTitle),
		st::settingsSendTypePadding);

	const auto refreshStatus = [=] {
		auto text = StateLabel(manager->state());
		if (!manager->config().selectedNode.isEmpty()) {
			text += u" — "_q + manager->config().selectedNode;
		}
		statusLabel->setText(text);
	};

	const auto subField = content->add(
		object_ptr<Ui::InputField>(
			content,
			st::defaultInputField,
			tr::lng_beygram_network_sub_placeholder(),
			manager->config().subscriptionUrl),
		st::settingsSendTypePadding);

	AddButtonWithIcon(
		content,
		tr::lng_beygram_network_import_btn(),
		st::settingsButton
	)->setClickedCallback([=] {
		manager->importSubscriptionUrl(
			subField->getLastText(),
			[=](bool, QString msg) {
				statusLabel->setText(msg);
			});
	});

	AddButtonWithIcon(
		content,
		tr::lng_beygram_network_connect_btn(),
		st::settingsButton
	)->setClickedCallback([=] {
		if (manager->state() == NetworkState::Connected) {
			manager->stop();
			refreshStatus();
		} else {
			QString err;
			if (!manager->start(&err) && !err.isEmpty()) {
				statusLabel->setText(err);
			} else {
				refreshStatus();
			}
		}
	});

	AddButtonWithIcon(
		content,
		tr::lng_beygram_network_test_delay_btn(),
		st::settingsButton
	)->setClickedCallback([=] {
		manager->testAllDelays([=] {
			refreshStatus();
		});
	});

	const auto autoConnect = content->add(
		object_ptr<Ui::Checkbox>(
			content,
			tr::lng_beygram_network_auto_connect(tr::now),
			manager->config().autoConnect,
			st::defaultBoxCheckbox),
		st::settingsSendTypePadding);
	autoConnect->checkedChanges(
	) | rpl::on_next([=](bool checked) {
		manager->setAutoConnect(checked);
	}, autoConnect->lifetime());

	const auto autoBest = content->add(
		object_ptr<Ui::Checkbox>(
			content,
			tr::lng_beygram_network_auto_best(tr::now),
			manager->config().autoSelectBest,
			st::defaultBoxCheckbox),
		st::settingsSendTypePadding);
	autoBest->checkedChanges(
	) | rpl::on_next([=](bool checked) {
		manager->setAutoSelectBest(checked);
	}, autoBest->lifetime());

	AddButtonWithIcon(
		content,
		tr::lng_beygram_network_copy_diag_btn(),
		st::settingsButton
	)->setClickedCallback([=] {
		QGuiApplication::clipboard()->setText(
			manager->sanitizedLogs().join(QLatin1Char('\n')));
	});

	Ui::ResizeFitChild(this, content);
}

} // namespace

Type BeyGramNetworkId() {
	return BeyGramNetwork::Id();
}

namespace Builder {

SectionBuildMethod BeyGramNetworkSection = kMeta.build;

} // namespace Builder
} // namespace Settings
