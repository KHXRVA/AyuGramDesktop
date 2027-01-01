// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_sync.h"

#include "lang_auto.h"
#include "ayu/features/sync/sync_engine.h"
#include "ayu/features/remote/remote_settings.h"
#include "ayu/ui/settings/settings_main.h"
#include "base/unixtime.h"
#include "boxes/abstract_box.h"
#include "data/data_channel.h"
#include "data/data_folder.h"
#include "data/data_session.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "history/history.h"
#include "main/main_session.h"
#include "qr/qr_generate.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "styles/style_ayu_icons.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace Settings {

using namespace Builder;

namespace {

constexpr auto kQrMargin = 12;
constexpr auto kQrSealColor = QRgb(0xFFCC2139);

const auto kMediaLimits = std::vector<int>{
	AyuSync::kMediaNone,
	10,
	50,
	200,
	AyuSync::kMediaAll,
};

void Show(object_ptr<Ui::BoxContent> box) {
	Ui::show(std::move(box), Ui::LayerOption::KeepOther);
}

[[nodiscard]] QString MediaText(int limit) {
	return (limit == AyuSync::kMediaNone)
		? tr::ayu_SyncMediaNone(tr::now)
		: (limit == AyuSync::kMediaAll)
		? tr::ayu_SyncMediaAll(tr::now)
		: tr::ayu_SyncMediaSize(tr::now, lt_size, QString::number(limit));
}

[[nodiscard]] QString StatusText(const AyuSync::Status &status) {
	if (status.paused) {
		return YoruRemote::DisabledText(u"sync"_q);
	} else if (!status.enabled) {
		return tr::ayu_SyncStateOff(tr::now);
	} else if (status.problem == AyuSync::Problem::Channel) {
		return tr::ayu_SyncStateChannel(tr::now);
	} else if (!status.ready) {
		return tr::ayu_SyncStateStart(tr::now);
	}
	const auto text = tr::ayu_SyncStateOk(
		tr::now,
		lt_time,
		QLocale().toString(
			base::unixtime::parse(status.checked).time(),
			QLocale::ShortFormat),
		lt_received,
		QString::number(status.received),
		lt_waiting,
		QString::number(status.waiting));
	return (status.problem == AyuSync::Problem::Unreadable)
		? (text + '\n' + tr::ayu_SyncStateUnreadable(tr::now))
		: text;
}

void WithWarning(Fn<void()> confirmed) {
	Show(Ui::MakeConfirmBox({
		.text = tr::ayu_SyncWarning(tr::now),
		.confirmed = [=](Fn<void()> close) {
			close();
			confirmed();
		},
		.confirmText = tr::ayu_SyncWarningAction(),
	}));
}

void PasteKeyBox(
		not_null<Ui::GenericBox*> box,
		base::weak_ptr<AyuSync::Engine> engine) {
	box->setTitle(tr::ayu_SyncPaste());
	const auto field = box->addRow(object_ptr<Ui::InputField>(
		box,
		st::defaultInputField,
		rpl::single(u"yoru-sync:1:\u2026"_q)));
	const auto submit = [=] {
		const auto text = field->getLastText();
		if (!AyuSync::Key::Parse(text)) {
			field->showError();
			box->showToast(tr::ayu_SyncErrorKey(tr::now));
			return;
		}
		box->closeBox();
		WithWarning([=] {
			const auto strong = engine.get();
			if (strong && !strong->connect(text)) {
				Ui::Toast::Show(tr::ayu_SyncErrorKey(tr::now));
			}
		});
	};
	field->submits() | rpl::on_next(submit, field->lifetime());
	box->setFocusCallback([=] { field->setFocusFast(); });
	box->addButton(tr::lng_continue(), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

void KeyBox(not_null<Ui::GenericBox*> box, const QString &key) {
	box->setTitle(tr::ayu_SyncKey());
	const auto data = Qr::Encode(key.toUtf8(), Qr::Redundancy::Medium);
	const auto margin = style::ConvertScale(kQrMargin);
	const auto available = st::boxWidth
		- st::boxRowPadding.left()
		- st::boxRowPadding.right()
		- 2 * margin;
	const auto pixel = std::max(available / data.size, 1);
	const auto image = Qr::Generate(
		data,
		pixel * style::DevicePixelRatio(),
		Qt::black,
		Qt::white);
	const auto side = data.size * pixel;
	const auto code = box->addRow(
		object_ptr<Ui::RpWidget>(box),
		st::boxRowPadding,
		style::al_top);
	code->resize(side + 2 * margin, side + 2 * margin);
	code->setNaturalWidth(side + 2 * margin);
	code->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(code);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawRoundedRect(code->rect(), st::boxRadius, st::boxRadius);
		p.drawImage(QRect(margin, margin, side, side), image);
		st::yoruQrSeal.paintInCenter(p, code->rect(), QColor(kQrSealColor));
		st::yoruQrTorii.paintInCenter(p, code->rect(), Qt::white);
	}, code->lifetime());
	box->addSkip(st::boxMediumSkip);
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::ayu_SyncKeyNote(),
		st::boxLabel));
	box->addButton(tr::ayu_SyncKeyCopy(), [=] {
		QGuiApplication::clipboard()->setText(key);
		box->showToast(tr::ayu_SyncKeyCopied(tr::now));
	});
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}

[[nodiscard]] std::vector<not_null<ChannelData*>> SuitableChannels(
		not_null<Main::Session*> session) {
	auto result = std::vector<not_null<ChannelData*>>();
	const auto add = [&](not_null<Dialogs::MainList*> list) {
		for (const auto &row : list->indexed()->all()) {
			const auto history = row->history();
			const auto channel = history
				? history->peer->asChannel()
				: nullptr;
			if (channel
				&& channel->isBroadcast()
				&& channel->amCreator()
				&& !channel->isPublic()) {
				result.push_back(channel);
			}
		}
	};
	add(session->data().chatsList());
	if (const auto archive = session->data().folderLoaded(
			Data::Folder::kId)) {
		add(archive->chatsList());
	}
	return result;
}

void ChooseChannel(
		not_null<Main::Session*> session,
		not_null<AyuSync::Engine*> engine) {
	const auto channels = SuitableChannels(session);
	if (channels.empty()) {
		Ui::Toast::Show(tr::ayu_SyncNoChannels(tr::now));
		return;
	}
	auto names = std::vector<QString>();
	for (const auto &channel : channels) {
		names.push_back(channel->name());
	}
	const auto weak = base::make_weak(engine);
	Show(Box([=](not_null<Ui::GenericBox*> box) {
		SingleChoiceBox(box, {
			.title = tr::ayu_SyncChoose(),
			.options = names,
			.initialSelection = -1,
			.callback = [=](int index) {
				const auto channel = channels[index];
				WithWarning([=] {
					const auto strong = weak.get();
					if (strong && !strong->useChannel(channel)) {
						Ui::Toast::Show(tr::ayu_SyncErrorChannel(tr::now));
					}
				});
			},
		});
	}));
}

void FillStart(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		not_null<AyuSync::Engine*> engine) {
	const auto weak = base::make_weak(engine);
	const auto session = &controller->session();
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncAbout());
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::ayu_SyncFirst());
	const auto creating = container->lifetime().make_state<bool>(false);
	AddButtonWithIcon(
		container,
		tr::ayu_SyncCreate(),
		st::settingsButton,
		{ &st::menuIconChannel }
	)->setClickedCallback([=] {
		WithWarning(crl::guard(container, [=] {
			const auto strong = weak.get();
			if (!strong || std::exchange(*creating, true)) {
				return;
			}
			strong->createChannel(crl::guard(container, [=](bool success) {
				*creating = false;
				if (!success) {
					Ui::Toast::Show(tr::ayu_SyncErrorCreate(tr::now));
				}
			}));
		}));
	});
	AddButtonWithIcon(
		container,
		tr::ayu_SyncChoose(),
		st::settingsButton,
		{ &st::menuIconShowInChat }
	)->setClickedCallback([=] {
		if (const auto strong = weak.get()) {
			ChooseChannel(session, strong);
		}
	});
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncFirstNote());
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::ayu_SyncNext());
	AddButtonWithIcon(
		container,
		tr::ayu_SyncPaste(),
		st::settingsButton,
		{ &st::menuIconLink }
	)->setClickedCallback([=] {
		Show(Box(PasteKeyBox, weak));
	});
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncNextNote());
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncWarning());
}

void FillConnected(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		not_null<AyuSync::Engine*> engine,
		const AyuSync::Status &status) {
	const auto weak = base::make_weak(engine);
	Ui::AddSkip(container);
	const auto enabled = container->add(object_ptr<Ui::SettingsButton>(
		container,
		tr::ayu_SyncEnabled(),
		st::settingsButtonNoIcon));
	enabled->toggleOn(rpl::single(status.enabled));
	if (status.paused) {
		enabled->setAttribute(Qt::WA_TransparentForMouseEvents);
		enabled->setColorOverride(st::windowSubTextFg->c);
	}
	enabled->toggledChanges() | rpl::on_next([=](bool value) {
		crl::on_main(container, [=] {
			if (const auto strong = weak.get()) {
				strong->setEnabled(value);
			}
		});
	}, enabled->lifetime());
	Ui::AddSkip(container);
	Ui::AddDividerText(container, rpl::single(rpl::empty) | rpl::then(
		engine->changes()
	) | rpl::map([=] {
		const auto strong = weak.get();
		return strong ? StatusText(strong->status()) : QString();
	}));
	Ui::AddSkip(container);
	AddButtonWithIcon(
		container,
		tr::ayu_SyncNow(),
		st::settingsButton,
		{ &st::menuIconRestore }
	)->setClickedCallback([=] {
		if (const auto strong = weak.get()) {
			strong->checkNow();
		}
	});
	AddButtonWithIcon(
		container,
		tr::ayu_SyncKey(),
		st::settingsButton,
		{ &st::menuIconQrCode }
	)->setClickedCallback([=] {
		if (const auto strong = weak.get()) {
			Show(Box(KeyBox, strong->keyText()));
		}
	});
	AddButtonWithIcon(
		container,
		tr::ayu_SyncOpenChannel(),
		st::settingsButton,
		{ &st::menuIconChannel }
	)->setClickedCallback([=] {
		const auto strong = weak.get();
		if (const auto channel = strong ? strong->channel() : nullptr) {
			controller->showPeerHistory(channel);
		}
	});
	const auto limit = container->lifetime().make_state<rpl::variable<int>>(
		status.mediaLimit);
	AddButtonWithLabel(
		container,
		tr::ayu_SyncMedia(),
		limit->value() | rpl::map(MediaText),
		st::settingsButton,
		{ &st::menuIconPhoto }
	)->setClickedCallback([=] {
		auto names = std::vector<QString>();
		for (const auto value : kMediaLimits) {
			names.push_back(MediaText(value));
		}
		const auto now = int(ranges::find(kMediaLimits, limit->current())
			- begin(kMediaLimits));
		Show(Box([=](not_null<Ui::GenericBox*> box) {
			SingleChoiceBox(box, {
				.title = tr::ayu_SyncMedia(),
				.options = names,
				.initialSelection = now,
				.callback = crl::guard(container, [=](int index) {
					*limit = kMediaLimits[index];
					if (const auto strong = weak.get()) {
						strong->setMediaLimit(kMediaLimits[index]);
					}
				}),
			});
		}));
	});
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncMediaNote());
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::ayu_SyncDevices());
	const auto addDevice = [&](const QString &name, const QString &label) {
		AddButtonWithLabel(
			container,
			rpl::single(name),
			rpl::single(label),
			st::settingsButtonNoIcon
		)->setAttribute(Qt::WA_TransparentForMouseEvents);
	};
#ifdef Q_OS_WIN
	addDevice(u"Windows"_q, tr::ayu_SyncDeviceThis(tr::now));
#else // Q_OS_WIN
	addDevice(u"Linux"_q, tr::ayu_SyncDeviceThis(tr::now));
#endif // Q_OS_WIN
	for (const auto &[dev, device] : status.devices) {
		addDevice(device.name, QLocale().toString(
			base::unixtime::parse(device.time),
			QLocale::ShortFormat));
	}
	Ui::AddSkip(container);
	Ui::AddDivider(container);
	Ui::AddSkip(container);
	const auto off = container->add(object_ptr<Ui::SettingsButton>(
		container,
		tr::ayu_SyncOff(),
		st::settingsAttentionButton));
	off->setClickedCallback([=] {
		Show(Ui::MakeConfirmBox({
			.text = tr::ayu_SyncOffText(tr::now),
			.confirmed = [=](Fn<void()> close) {
				close();
				if (const auto strong = weak.get()) {
					strong->disconnect();
				}
			},
			.confirmText = tr::ayu_SyncOffAction(),
			.confirmStyle = &st::attentionBoxButton,
		}));
	});
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::ayu_SyncWarning());
}

void BuildSync(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto result = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = result.data();
		const auto controller = ctx.controller;
		const auto engine = AyuSync::Find(&controller->session());
		if (!engine) {
			return { .widget = std::move(result) };
		}
		using Shape = std::tuple<bool, bool, bool, QStringList>;
		const auto shape = raw->lifetime().make_state<
			std::optional<Shape>>();
		const auto weak = base::make_weak(engine);
		const auto fill = [=] {
			const auto strong = weak.get();
			if (!strong) {
				return;
			}
			const auto status = strong->status();
			auto devices = QStringList();
			for (const auto &[dev, device] : status.devices) {
				devices.push_back(dev);
			}
			const auto now = Shape(
				status.connected,
				status.enabled,
				status.paused,
				devices);
			if (*shape == now) {
				return;
			}
			*shape = now;
			raw->clear();
			if (status.connected) {
				FillConnected(raw, controller, strong, status);
			} else {
				FillStart(raw, controller, strong);
			}
			if (const auto width = raw->width()) {
				raw->resizeToWidth(width);
			}
		};
		fill();
		engine->changes() | rpl::on_next([=] {
			crl::on_main(raw, fill);
		}, raw->lifetime());
		return { .widget = std::move(result) };
	});
}

const auto kMeta = BuildHelper({
	.id = AyuSyncSection::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategorySync,
	.icon = &st::menuIconRestore,
}, [](SectionBuilder &builder) {
	BuildSync(builder);
});

} // namespace

rpl::producer<QString> AyuSyncSection::title() {
	return tr::ayu_CategorySync();
}

AyuSyncSection::AyuSyncSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuSyncSection::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

} // namespace Settings
