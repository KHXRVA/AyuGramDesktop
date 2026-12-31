// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_plugins.h"

#include "lang_auto.h"
#include "ayu/features/plugins/plugin_runtime.h"
#include "ayu/features/plugins/plugins_manager.h"
#include "ayu/features/remote/remote_settings.h"
#include "ayu/ui/plugins/plugins_ui.h"
#include "ayu/ui/settings/settings_main.h"
#include "core/file_utilities.h"
#include "mainwindow.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include <QtCore/QDir>

namespace Settings {

using namespace Builder;

namespace {

void FillList(not_null<Ui::VerticalLayout*> container) {
	container->clear();
	const auto list = AyuPlugins::List();
	if (!list.empty()) {
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, tr::ayu_PluginsInstalledTitle());
		for (const auto &info : list) {
			const auto id = info.meta.id;
			const auto button = AddButtonWithLabel(
				container,
				rpl::single(info.meta.name),
				rpl::single(AyuPlugins::StatusText(info)),
				st::settingsButtonNoIcon);
			button->setClickedCallback([=] {
				AyuPlugins::ShowPluginBox(id);
			});
		}
		Ui::AddSkip(container);
	}
	if (const auto width = container->width()) {
		container->resizeToWidth(width);
	}
}

void BuildPlugins(SectionBuilder &builder) {
	const auto controller = builder.controller();

	builder.addSkip();
	const auto status = std::make_shared<rpl::variable<QString>>();
	const auto toggles = std::make_shared<rpl::event_stream<bool>>();
	const auto enabled = builder.addButton({
		.id = u"ayu/plugins"_q,
		.title = tr::ayu_PluginsEnable(),
		.st = &st::settingsButtonNoIcon,
		.toggled = toggles->events_starting_with(AyuPlugins::Enabled()),
	});
	if (enabled) {
		enabled->toggledChanges(
		) | rpl::filter([](bool value) {
			return (value != AyuPlugins::Enabled());
		}) | rpl::on_next([=](bool value) {
			if (!value) {
				AyuPlugins::SetEnabled(false);
				return;
			}
			AyuPlugins::EnsureReady([=](const QString &text) {
				*status = text;
			}, [=](bool ready) {
				if (ready) {
					AyuPlugins::SetEnabled(true);
				}
				toggles->fire(AyuPlugins::Enabled());
			});
		}, enabled->lifetime());
		AyuPlugins::Changes() | rpl::on_next([=] {
			toggles->fire(AyuPlugins::Enabled());
		}, enabled->lifetime());
	}
	const auto paused = YoruRemote::DisabledText(u"plugins"_q);
	if (!paused.isEmpty()) {
		if (enabled) {
			enabled->setAttribute(Qt::WA_TransparentForMouseEvents);
			enabled->setColorOverride(st::windowSubTextFg->c);
		}
		builder.addDividerText(rpl::single(paused));
	}
	builder.addButton({
		.id = u"ayu/pluginsInstall"_q,
		.title = tr::ayu_PluginsInstallFile(),
		.st = &st::settingsButtonNoIcon,
		.label = status->value(),
		.onClick = [=] {
			FileDialog::GetOpenPath(
				QPointer<QWidget>(controller->widget()),
				tr::ayu_PluginsInstallFile(tr::now),
				u"Plugins (*.plugin)"_q,
				[](FileDialog::OpenResult &&result) {
					if (!result.paths.isEmpty()) {
						AyuPlugins::ShowInstallFromFile(result.paths.front());
					}
				});
		},
	});
	builder.addButton({
		.id = u"ayu/pluginsFolder"_q,
		.title = tr::ayu_PluginsFolder(),
		.st = &st::settingsButtonNoIcon,
		.onClick = [] {
			const auto path = QDir(AyuPlugins::RootPath()).absolutePath();
			if (QDir().mkpath(path)) {
				File::Launch(path);
			}
		},
	});
	builder.addSkip();
	builder.addDividerText(tr::ayu_PluginsAbout());

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto list = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = list.data();
		FillList(raw);
		AyuPlugins::Changes() | rpl::on_next([=] {
			crl::on_main(raw, [=] { FillList(raw); });
		}, raw->lifetime());
		return { .widget = std::move(list) };
	});
}

const auto kMeta = BuildHelper({
	.id = AyuPluginsSection::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryPlugins,
	.icon = &st::menuIconBot,
}, [](SectionBuilder &builder) {
	BuildPlugins(builder);
});

} // namespace

rpl::producer<QString> AyuPluginsSection::title() {
	return tr::ayu_CategoryPlugins();
}

AyuPluginsSection::AyuPluginsSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuPluginsSection::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

} // namespace Settings
