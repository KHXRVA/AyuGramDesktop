// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/plugins/plugins_ui.h"

#include "ayu/features/plugins/plugin_host.h"
#include "ayu/features/plugins/plugin_runtime.h"
#include "ayu/features/plugins/plugins_manager.h"
#include "ayu/ui/boxes/plugin_info_box.h"
#include "ayu/ui/toasts.h"
#include "ayu/utils/metadata_parsers.h"
#include "boxes/abstract_box.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/file_utilities.h"
#include "lang/lang_keys.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/rect.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "styles/style_ayu_icons.h"
#include "styles/style_boxes.h"
#include "styles/style_giveaway.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace AyuPlugins {
namespace {

constexpr auto kPositive = -1;
constexpr auto kNegative = -2;
constexpr auto kNeutral = -3;
constexpr auto kNoticeDuration = crl::time(8000);

struct ShownDialog {
	base::weak_qptr<Ui::BoxContent> box;
	rpl::event_stream<QJsonObject> updates;
};

base::flat_map<
	std::pair<QString, int>,
	std::shared_ptr<ShownDialog>> Dialogs;

void Show(object_ptr<Ui::BoxContent> box) {
	Ui::show(std::move(box), Ui::LayerOption::KeepOther);
}

void AddText(
		not_null<Ui::VerticalLayout*> container,
		const TextWithEntities &text,
		const style::FlatLabel &st = st::boxLabel) {
	container->add(
		object_ptr<Ui::FlatLabel>(container, rpl::single(text), st),
		st::boxRowPadding);
	Ui::AddSkip(container);
}

void AddTrust(
		not_null<Ui::VerticalLayout*> container,
		const TrustInfo &info) {
	const auto withPoint = [](const QString &title, const QString &point) {
		auto result = tr::bold(title);
		if (!point.isEmpty()) {
			result.append(u"\n\u2022 "_q).append(point);
		}
		return result;
	};
	if (info.trust == Trust::Impostor) {
		AddText(container, withPoint(
			tr::ayu_PluginsTrustImpostor(tr::now),
			tr::ayu_PluginsTrustImpostorAbout(tr::now)));
		return;
	} else if (info.trust == Trust::Blocked) {
		AddText(container, withPoint(
			tr::ayu_PluginsTrustBlocked(tr::now),
			info.reason));
		return;
	} else if (info.trust == Trust::Unknown) {
		AddText(container, withPoint(
			tr::ayu_PluginsTrustUnknown(tr::now),
			tr::ayu_PluginsTrustUnknownAbout(tr::now)));
		return;
	}
	const auto &seal = st::yoruDialogsBadgeSeal;
	const auto skip = seal.width() + st::boxRowPadding.left() / 4;
	const auto row = container->add(
		object_ptr<Ui::PaddingWrap<Ui::FlatLabel>>(
			container,
			object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(tr::bold(tr::ayu_PluginsTrustVerified(tr::now))),
				st::boxLabel),
			st::boxRowPadding + QMargins(skip, 0, 0, 0)));
	const auto icon = Ui::CreateChild<Ui::RpWidget>(row);
	icon->setAttribute(Qt::WA_TransparentForMouseEvents);
	icon->resize(seal.size());
	icon->show();
	icon->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(icon);
		const auto width = icon->width();
		st::yoruDialogsBadgeSeal.paint(p, 0, 0, width, QColor(229, 56, 59));
		st::yoruDialogsBadgeTorii.paint(
			p,
			0,
			0,
			width,
			QColor(255, 255, 255));
	}, icon->lifetime());
	row->heightValue() | rpl::on_next([=](int height) {
		icon->move(st::boxRowPadding.left(), (height - icon->height()) / 2);
	}, icon->lifetime());
	Ui::AddSkip(container);
}

[[nodiscard]] QString FindingText(const Finding &finding) {
	const auto &code = finding.code;
	const auto simple = [&]() -> QString {
		if (code == u"download_exec"_q) {
			return tr::ayu_PluginsFindDownloadExec(tr::now);
		} else if (code == u"hidden_exec"_q) {
			return tr::ayu_PluginsFindHiddenExec(tr::now);
		} else if (code == u"steal_session"_q) {
			return tr::ayu_PluginsFindStealSession(tr::now);
		} else if (code == u"steal_foreign"_q || code == u"foreign_files"_q) {
			return tr::ayu_PluginsFindForeign(tr::now);
		} else if (code == u"embedded_program"_q) {
			return tr::ayu_PluginsFindProgram(tr::now);
		} else if (code == u"delete_account"_q) {
			return tr::ayu_PluginsFindDeleteAccount(tr::now);
		} else if (code == u"session_files"_q) {
			return tr::ayu_PluginsFindSession(tr::now);
		} else if (code == u"account_access"_q) {
			return tr::ayu_PluginsFindAccount(tr::now);
		} else if (code == u"spend_money"_q) {
			return tr::ayu_PluginsFindMoney(tr::now);
		} else if (code == u"dynamic_exec"_q) {
			return tr::ayu_PluginsFindDynamic(tr::now);
		} else if (code == u"run_process"_q) {
			return tr::ayu_PluginsFindProcess(tr::now);
		} else if (code == u"native_library"_q) {
			return tr::ayu_PluginsFindLibrary(tr::now);
		} else if (code == u"obfuscated"_q) {
			return tr::ayu_PluginsFindObfuscated(tr::now);
		}
		return code;
	}();
	return finding.line
		? tr::ayu_PluginsFindLine(
			tr::now,
			lt_text,
			simple,
			lt_line,
			QString::number(finding.line))
		: simple;
}

[[nodiscard]] TextWithEntities VerdictText(const Verdict &verdict) {
	auto result = TextWithEntities();
	result.append(tr::bold((verdict.verdict == u"danger"_q)
		? tr::ayu_PluginsVerdictDanger(tr::now)
		: (verdict.verdict == u"warn"_q)
		? tr::ayu_PluginsVerdictWarn(tr::now)
		: (verdict.verdict == u"ok"_q)
		? tr::ayu_PluginsVerdictOk(tr::now)
		: tr::ayu_PluginsVerdictUnreadable(tr::now)));
	auto shown = base::flat_set<QString>();
	const auto stolen = ranges::contains(
		verdict.findings,
		u"steal_session"_q,
		&Finding::code);
	for (const auto &finding : verdict.findings) {
		if (finding.level != u"info"_q
			&& (!stolen || finding.code != u"session_files"_q)) {
			const auto text = FindingText(finding);
			if (shown.emplace(text).second) {
				result.append(u"\n\u2022 "_q).append(text);
			}
		}
	}
	return result;
}

[[nodiscard]] TextWithEntities DesktopText(const Verdict &verdict) {
	auto result = tr::bold((verdict.desktop == u"full"_q)
		? tr::ayu_PluginsDesktopFull(tr::now)
		: (verdict.desktop == u"part"_q)
		? tr::ayu_PluginsDesktopPart(tr::now)
		: tr::ayu_PluginsDesktopNone(tr::now));
	for (const auto &reason : verdict.reasons) {
		result.append(u"\n\u2022 "_q).append((reason == u"android_code"_q)
			? tr::ayu_PluginsReasonCode(tr::now)
			: (reason == u"hooks"_q)
			? tr::ayu_PluginsReasonHooks(tr::now)
			: tr::ayu_PluginsReasonInterface(tr::now));
	}
	return result;
}

[[nodiscard]] TextWithEntities PermissionsText(const Verdict &verdict) {
	auto result = tr::bold(verdict.permissions.isEmpty()
		? tr::ayu_PluginsPermissionsNone(tr::now)
		: tr::ayu_PluginsPermissionsTitle(tr::now));
	for (const auto &permission : verdict.permissions) {
		result.append(u"\n\u2022 "_q).append(PermissionName(permission));
		if (permission == u"network"_q && !verdict.hosts.isEmpty()) {
			constexpr auto kMaxHosts = 6;
			result.append(u": "_q).append(
				verdict.hosts.mid(0, kMaxHosts).join(u", "_q));
			if (verdict.hosts.size() > kMaxHosts) {
				result.append(u"\u2026"_q);
			}
		}
	}
	return result;
}

void SetWideButton(
		not_null<Ui::GenericBox*> box,
		rpl::producer<QString> text,
		Fn<void()> callback) {
	box->clearButtons();
	const auto button = box->addButton(std::move(text), std::move(callback));
	const auto width = box->width()
		- rect::m::sum::h(st::giveawayGiftCodeBox.buttonPadding);
	button->widthValue() | rpl::filter([=] {
		return (button->widthNoMargins() != width);
	}) | rpl::on_next([=] {
		button->resizeToWidth(width);
	}, button->lifetime());
}

void DisclaimerBox(not_null<Ui::GenericBox*> box, Fn<void(bool)> done) {
	const auto finished = box->lifetime().make_state<bool>(false);
	box->setTitle(tr::ayu_PluginsDisclaimerTitle());
	box->setWidth(st::boxWideWidth);
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::ayu_PluginsDisclaimerText(),
		st::boxLabel));
	box->addSkip(st::boxMediumSkip);
	const auto agreed = box->addRow(object_ptr<Ui::Checkbox>(
		box,
		tr::ayu_PluginsDisclaimerAgree(tr::now),
		false,
		st::defaultBoxCheckbox));
	agreed->setAllowTextLines(2);
	box->addButton(tr::ayu_PluginsDisclaimerEnable(), [=] {
		if (!agreed->checked()) {
			box->showToast(tr::ayu_PluginsDisclaimerNeedAgree(tr::now));
			return;
		}
		*finished = true;
		Accept();
		box->closeBox();
		done(true);
	});
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	box->boxClosing() | rpl::on_next([=] {
		if (!*finished) {
			done(false);
		}
	}, box->lifetime());
}

void EditValueBox(
		not_null<Ui::GenericBox*> box,
		const QString &title,
		const QString &value,
		bool multiline,
		int limit,
		Fn<void(QString)> save) {
	box->setTitle(rpl::single(title));
	const auto field = box->addRow(object_ptr<Ui::InputField>(
		box,
		multiline ? st::newGroupDescription : st::defaultInputField,
		multiline
			? Ui::InputField::Mode::MultiLine
			: Ui::InputField::Mode::SingleLine,
		rpl::single(QString()),
		value));
	if (limit > 0) {
		field->setMaxLength(limit);
	}
	const auto submit = [=] {
		const auto text = field->getLastText();
		box->closeBox();
		save(text);
	};
	field->submits() | rpl::on_next(submit, field->lifetime());
	box->setFocusCallback([=] { field->setFocusFast(); });
	box->addButton(tr::lng_settings_save(), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

void SettingsPageBox(
	not_null<Ui::GenericBox*> box,
	const QString &id,
	const QString &title,
	int page);

void AddHint(
		not_null<Ui::VerticalLayout*> container,
		const QString &text) {
	if (!text.isEmpty()) {
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				text,
				st::boxDividerLabel),
			st::settingsButtonNoIcon.padding);
	}
}

void AddSettingsRow(
		not_null<Ui::VerticalLayout*> container,
		const QString &id,
		const QJsonObject &row) {
	const auto type = row.value(u"type"_q).toString();
	const auto text = row.value(u"text"_q).toString();
	const auto key = row.value(u"key"_q).toString();
	const auto hint = row.value(u"subtext"_q).toString();
	const auto change = row.value(u"change"_q).toInt();
	if (type == u"Header"_q) {
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(text));
	} else if (type == u"Divider"_q) {
		Ui::AddSkip(container);
		if (text.isEmpty()) {
			Ui::AddDivider(container);
		} else {
			Ui::AddDividerText(container, rpl::single(text));
		}
		Ui::AddSkip(container);
	} else if (type == u"Switch"_q) {
		const auto button = container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(text),
			st::settingsButtonNoIcon));
		button->toggleOn(rpl::single(row.value(u"value"_q).toBool()));
		button->toggledChanges() | rpl::on_next([=](bool value) {
			ChangeSetting(id, key, value, change);
		}, button->lifetime());
		AddHint(container, hint);
	} else if (type == u"Selector"_q) {
		auto options = std::vector<QString>();
		for (const auto &item : row.value(u"items"_q).toArray()) {
			options.push_back(item.toString());
		}
		if (options.empty()) {
			return;
		}
		const auto limit = int(options.size()) - 1;
		const auto now = container->lifetime().make_state<
			rpl::variable<int>>(
				std::clamp(row.value(u"value"_q).toInt(), 0, limit));
		const auto button = Settings::AddButtonWithLabel(
			container,
			rpl::single(text),
			now->value() | rpl::map([=](int index) {
				return options[index];
			}),
			st::settingsButtonNoIcon);
		button->setClickedCallback([=] {
			Show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = rpl::single(text),
					.options = options,
					.initialSelection = now->current(),
					.callback = [=](int index) {
						*now = index;
						ChangeSetting(id, key, index, change);
					},
				});
			}));
		});
		AddHint(container, hint);
	} else if (type == u"Input"_q || type == u"EditText"_q) {
		const auto multiline = row.value(u"multiline"_q).toBool();
		const auto limit = row.value(u"max"_q).toInt();
		const auto now = container->lifetime().make_state<
			rpl::variable<QString>>(row.value(u"value"_q).toString());
		const auto button = Settings::AddButtonWithLabel(
			container,
			rpl::single(text),
			now->value() | rpl::map([](const QString &value) {
				constexpr auto kShown = 24;
				const auto line = value.simplified();
				return (line.size() > kShown)
					? (line.left(kShown) + u"\u2026"_q)
					: line;
			}),
			st::settingsButtonNoIcon);
		button->setClickedCallback([=] {
			Show(Box(
				EditValueBox,
				text,
				now->current(),
				multiline,
				limit,
				crl::guard(button, [=](QString value) {
					*now = value;
					ChangeSetting(id, key, value, change);
				})));
		});
		AddHint(container, hint);
	} else if (type == u"Text"_q) {
		const auto click = row.value(u"click"_q).toInt();
		const auto page = row.value(u"page"_q).toInt();
		if (!click && !page) {
			AddHint(container, text);
			AddHint(container, hint);
			return;
		}
		const auto button = container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(text),
			row.value(u"red"_q).toBool()
				? st::settingsAttentionButton
				: st::settingsButtonNoIcon));
		button->setClickedCallback([=] {
			if (page) {
				Show(Box(SettingsPageBox, id, text, page));
			} else {
				RunCallback(id, click);
			}
		});
		AddHint(container, hint);
	} else {
		AddHint(container, tr::ayu_PluginsSettingUnsupported(tr::now));
	}
}

void AddSettings(
		not_null<Ui::VerticalLayout*> container,
		const QString &id,
		int page) {
	const auto fill = [=] {
		RequestSettings(id, page, crl::guard(container, [=](QJsonArray rows) {
			container->clear();
			for (const auto &row : rows) {
				AddSettingsRow(container, id, row.toObject());
			}
			if (const auto width = container->width()) {
				container->resizeToWidth(width);
			}
		}));
	};
	fill();
	SettingsReloads(
	) | rpl::filter([=](const QString &changed) {
		return (changed == id);
	}) | rpl::on_next(fill, container->lifetime());
}

void SettingsPageBox(
		not_null<Ui::GenericBox*> box,
		const QString &id,
		const QString &title,
		int page) {
	box->setTitle(rpl::single(title));
	box->setWidth(st::boxWideWidth);
	AddSettings(
		box->verticalLayout()->add(
			object_ptr<Ui::VerticalLayout>(box->verticalLayout())),
		id,
		page);
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}

void LogBox(not_null<Ui::GenericBox*> box, const QString &id) {
	const auto text = Log(id).join('\n');
	box->setTitle(tr::ayu_PluginsLog());
	box->setWidth(st::boxWideWidth);
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		text.isEmpty() ? tr::ayu_PluginsLogEmpty(tr::now) : text,
		st::boxLabel));
	label->setSelectable(true);
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	if (!text.isEmpty()) {
		box->addLeftButton(tr::ayu_PluginsLogCopy(), [=] {
			QGuiApplication::clipboard()->setText(text);
			box->showToast(tr::lng_text_copied(tr::now));
		});
	}
}

void RemoveBox(
		not_null<Ui::GenericBox*> box,
		const QString &id,
		const QString &name,
		Fn<void()> removed) {
	const auto data = std::make_shared<QPointer<Ui::Checkbox>>();
	Ui::ConfirmBox(box, {
		.text = tr::ayu_PluginsRemoveSure(tr::now, lt_name, name),
		.confirmed = [=](Fn<void()> close) {
			const auto withData = *data && (*data)->checked();
			close();
			removed();
			Remove(id, withData);
		},
		.confirmText = tr::lng_box_delete(),
		.confirmStyle = &st::attentionBoxButton,
	});
	*data = box->addRow(object_ptr<Ui::Checkbox>(
		box,
		tr::ayu_PluginsRemoveData(tr::now),
		false,
		st::defaultBoxCheckbox));
}

void PluginBox(not_null<Ui::GenericBox*> box, const QString &id) {
	const auto info = Find(id);
	if (!info) {
		box->closeBox();
		return;
	}
	box->setTitle(rpl::single(info->meta.name));
	box->setWidth(st::boxWideWidth);
	const auto layout = box->verticalLayout();
	const auto content = layout->add(
		object_ptr<Ui::VerticalLayout>(layout));
	const auto settings = layout->add(
		object_ptr<Ui::VerticalLayout>(layout));
	const auto wasRunning = box->lifetime().make_state<bool>(false);

	const auto fill = [=] {
		const auto info = Find(id);
		if (!info) {
			box->closeBox();
			return;
		}
		content->clear();
		AddText(
			content,
			TextWithEntities{ info->meta.author.isEmpty()
				? info->meta.version
				: (info->meta.version
					+ u" \u2022 "_q
					+ info->meta.author) },
			st::boxDividerLabel);
		AddTrust(content, info->trust);
		const auto blocked = (info->trust.trust == Trust::Blocked)
			|| (info->trust.trust == Trust::Impostor);
		if (!info->error.isEmpty() && !blocked) {
			AddText(content, TextWithEntities{ ErrorText(info->error) });
		}
		const auto toggle = content->add(object_ptr<Ui::SettingsButton>(
			content,
			tr::ayu_PluginsPluginEnabled(),
			st::settingsButtonNoIcon));
		toggle->toggleOn(rpl::single(info->enabled));
		toggle->setToggleLocked(blocked && !info->enabled);
		toggle->toggledChanges() | rpl::on_next([=](bool enabled) {
			if (enabled && !info->approved) {
				const auto path = FilePath(id);
				box->closeBox();
				ShowInstallFromFile(path);
				return;
			}
			crl::on_main(content, [=] { SetPluginEnabled(id, enabled); });
		}, toggle->lifetime());
		if (!info->permissions.isEmpty()) {
			Ui::AddSkip(content);
			Ui::AddDivider(content);
			Ui::AddSkip(content);
			Ui::AddSubsectionTitle(content, tr::ayu_PluginsAccess());
			for (const auto &name : info->permissions) {
				const auto button = content->add(
					object_ptr<Ui::SettingsButton>(
						content,
						rpl::single(PermissionName(name)),
						st::settingsButtonNoIcon));
				button->toggleOn(rpl::single(info->granted.contains(name)));
				button->toggledChanges() | rpl::on_next([=](bool allowed) {
					crl::on_main(content, [=] {
						SetPermission(id, name, allowed);
					});
				}, button->lifetime());
			}
		}
		Ui::AddSkip(content);
		Ui::AddDivider(content);
		Ui::AddSkip(content);
		const auto log = content->add(object_ptr<Ui::SettingsButton>(
			content,
			tr::ayu_PluginsLog(),
			st::settingsButtonNoIcon));
		log->setClickedCallback([=] { Show(Box(LogBox, id)); });
		const auto remove = content->add(object_ptr<Ui::SettingsButton>(
			content,
			tr::ayu_PluginsRemove(),
			st::settingsAttentionButton));
		remove->setClickedCallback([=] {
			Show(Box(
				RemoveBox,
				id,
				info->meta.name,
				crl::guard(box, [=] { box->closeBox(); })));
		});
		if (const auto width = content->width()) {
			content->resizeToWidth(width);
		}
		if (info->running != *wasRunning) {
			*wasRunning = info->running;
			settings->clear();
			if (info->running && info->hasSettings) {
				Ui::AddSkip(settings);
				Ui::AddDivider(settings);
				AddSettings(
					settings->add(
						object_ptr<Ui::VerticalLayout>(settings)),
					id,
					0);
			}
			if (const auto width = settings->width()) {
				settings->resizeToWidth(width);
			}
		}
	};
	fill();
	Changes() | rpl::on_next([=] {
		crl::on_main(box, fill);
	}, box->lifetime());
	box->addButton(tr::lng_close(), [=] { box->closeBox(); });
}

void PluginDialogBox(
		not_null<Ui::GenericBox*> box,
		const QString &id,
		int number,
		const QJsonObject &data,
		std::shared_ptr<ShownDialog> shown) {
	const auto handled = box->lifetime().make_state<bool>(false);
	const auto title = box->lifetime().make_state<rpl::variable<QString>>(
		data.value(u"title"_q).toString());
	const auto text = box->lifetime().make_state<rpl::variable<QString>>(
		data.value(u"message"_q).toString());
	const auto info = Find(id);
	const auto name = info ? info->meta.name : id;
	box->setTitle(title->value() | rpl::map([=](const QString &value) {
		return value.isEmpty() ? name : value;
	}));
	const auto label = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		text->value(),
		st::boxLabel));
	label->setSelectable(true);
	shown->updates.events() | rpl::on_next([=](const QJsonObject &data) {
		*title = data.value(u"title"_q).toString();
		*text = data.value(u"message"_q).toString();
	}, box->lifetime());

	const auto fields = data.value(u"fields"_q).toObject();
	for (const auto &value : fields.value(u"labels"_q).toArray()) {
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			value.toString(),
			st::boxLabel));
	}
	const auto inputs = box->lifetime().make_state<
		std::vector<Ui::InputField*>>();
	for (const auto &value : fields.value(u"inputs"_q).toArray()) {
		const auto input = value.toObject();
		inputs->push_back(box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(input.value(u"hint"_q).toString()),
			input.value(u"text"_q).toString())));
	}
	if (!inputs->empty()) {
		const auto first = inputs->front();
		box->setFocusCallback([=] { first->setFocusFast(); });
	}

	const auto finish = [=](const QString &event, int value) {
		if (std::exchange(*handled, true)) {
			return;
		}
		if (!inputs->empty()) {
			auto texts = QJsonArray();
			for (const auto input : *inputs) {
				texts.push_back(input->getLastText());
			}
			DialogEvent(id, number, u"text"_q, texts);
		}
		DialogEvent(id, number, event, value);
	};
	auto index = 0;
	for (const auto &value : data.value(u"items"_q).toArray()) {
		const auto button = box->verticalLayout()->add(
			object_ptr<Ui::SettingsButton>(
				box->verticalLayout(),
				rpl::single(value.toString()),
				st::settingsButtonNoIcon));
		const auto current = index++;
		button->setClickedCallback([=] { finish(u"item"_q, current); });
	}
	const auto buttons = data.value(u"buttons"_q).toObject();
	const auto red = data.value(u"red"_q).toArray();
	const auto add = [&](int code, bool left) {
		const auto text = buttons.value(QString::number(code)).toString();
		if (text.isEmpty()) {
			return false;
		}
		const auto callback = [=] { finish(u"button"_q, code); };
		const auto &st = red.contains(code)
			? st::attentionBoxButton
			: st::defaultBoxButton;
		if (left) {
			box->addLeftButton(rpl::single(text), callback, st);
		} else {
			box->addButton(rpl::single(text), callback, st);
		}
		return true;
	};
	const auto positive = add(kPositive, false);
	const auto negative = add(kNegative, false);
	add(kNeutral, true);
	if (!positive && !negative) {
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}
	box->boxClosing() | rpl::on_next([=] {
		Dialogs.remove({ id, number });
		if (!std::exchange(*handled, true)) {
			DialogEvent(id, number, u"closed"_q);
		}
	}, box->lifetime());
}

} // namespace

QString PermissionName(const QString &id) {
	if (id == u"outgoing"_q) {
		return tr::ayu_PluginsAccessOutgoing(tr::now);
	} else if (id == u"incoming"_q) {
		return tr::ayu_PluginsAccessIncoming(tr::now);
	} else if (id == u"send"_q) {
		return tr::ayu_PluginsAccessSend(tr::now);
	} else if (id == u"network"_q) {
		return tr::ayu_PluginsAccessNetwork(tr::now);
	} else if (id == u"requests"_q) {
		return tr::ayu_PluginsAccessRequests(tr::now);
	}
	return id;
}

QString ErrorText(const QString &error) {
	return (error == u"client"_q)
		? tr::ayu_PluginsErrorClient(tr::now)
		: (error == u"hang"_q)
		? tr::ayu_PluginsErrorHang(tr::now)
		: (error == u"load"_q)
		? tr::ayu_PluginsErrorLoad(tr::now)
		: (error == u"processor"_q)
		? tr::ayu_PluginsErrorProcessor(tr::now)
		: (error == u"start"_q)
		? tr::ayu_PluginsErrorStart(tr::now)
		: tr::ayu_PluginsErrorCrash(tr::now);
}

QString StatusText(const Info &info) {
	return (info.trust.trust == Trust::Blocked
		|| (info.trust.trust == Trust::Impostor && !info.enabled))
		? tr::ayu_PluginsStatusBlocked(tr::now)
		: !info.approved
		? tr::ayu_PluginsStatusNew(tr::now)
		: !info.error.isEmpty()
		? tr::ayu_PluginsStatusError(tr::now)
		: !info.enabled
		? tr::ayu_PluginsStatusOff(tr::now)
		: info.running
		? tr::ayu_PluginsStatusOn(tr::now)
		: tr::ayu_PluginsStatusStarting(tr::now);
}

QString RuntimeSizeText() {
	return QString::number(
		(RuntimeDownloadSize() + 512 * 1024) / (1024 * 1024));
}

void ShowToast(
		const QString &plugin,
		const QString &kind,
		const QString &text,
		const QString &button,
		Fn<void()> callback,
		int duration) {
	auto config = Ui::Toast::Config{
		.title = plugin,
		.text = { text.isEmpty()
			? ((kind == u"copied"_q)
				? tr::lng_text_copied(tr::now)
				: tr::ayu_PluginsSaved(tr::now))
			: text.left(1000) },
		.duration = std::clamp(
			crl::time(duration ? duration : 3000),
			crl::time(1500),
			crl::time(10000)),
	};
	if (callback) {
		Ayu::Ui::ShowToastWithAction(
			std::move(config),
			(button == u"undo"_q)
				? tr::ayu_PluginsUndo(tr::now)
				: button,
			std::move(callback));
	} else {
		Ui::Toast::Show(std::move(config));
	}
}

void ShowNoticeLater(const QString &text) {
	const auto attempt = std::make_shared<Fn<void(int)>>();
	*attempt = [=](int left) {
		const auto window = Core::App().activePrimaryWindow();
		if (window && window->sessionController()) {
			Ui::Toast::Show({
				.text = { text },
				.duration = kNoticeDuration,
			});
		} else if (left > 0) {
			QTimer::singleShot(2000, qApp, [=] {
				if (!Core::Quitting()) {
					(*attempt)(left - 1);
				}
			});
		}
	};
	QTimer::singleShot(1500, qApp, [=] {
		if (!Core::Quitting()) {
			(*attempt)(30);
		}
	});
}

void ShowLinkConfirm(const QString &plugin, const QString &url) {
	Show(Ui::MakeConfirmBox({
		.text = tr::ayu_PluginsOpenLink(
			tr::now,
			lt_name,
			plugin,
			lt_link,
			url),
		.confirmed = [=](Fn<void()> close) {
			close();
			UrlClickHandler::Open(url);
		},
		.confirmText = tr::lng_open_link(),
	}));
}

void ShowDialog(const QString &id, int number, const QJsonObject &data) {
	CloseDialog(id, number);
	const auto shown = std::make_shared<ShownDialog>();
	Dialogs[{ id, number }] = shown;
	auto box = Box(PluginDialogBox, id, number, data, shown);
	shown->box = base::make_weak(box.data());
	Show(std::move(box));
}

void UpdateDialog(const QString &id, int number, const QJsonObject &data) {
	const auto i = Dialogs.find({ id, number });
	if (i != end(Dialogs)) {
		i->second->updates.fire_copy(data);
	}
}

void CloseDialog(const QString &id, int number) {
	const auto i = Dialogs.find({ id, number });
	if (i == end(Dialogs)) {
		return;
	}
	const auto shown = i->second;
	Dialogs.erase(i);
	if (const auto box = shown->box.get()) {
		box->closeBox();
	}
}

void CloseDialogs(const QString &id) {
	auto numbers = std::vector<int>();
	for (const auto &[key, shown] : Dialogs) {
		if (key.first == id) {
			numbers.push_back(key.second);
		}
	}
	for (const auto number : numbers) {
		CloseDialog(id, number);
	}
}

void EnsureReady(
		Fn<void(const QString &status)> progress,
		Fn<void(bool ready)> done) {
	if (!SandboxSupported()) {
		Ui::Toast::Show(tr::ayu_PluginsUnsupported(tr::now));
		done(false);
		return;
	} else if (!Accepted()) {
		Show(Box(DisclaimerBox, [=](bool agreed) {
			if (agreed) {
				EnsureReady(progress, done);
			} else {
				done(false);
			}
		}));
		return;
	} else if (RuntimeReady()) {
		done(true);
		return;
	}
	progress(tr::ayu_PluginsDownloading(tr::now, lt_percent, u"0"_q));
	DownloadRuntime([=](int64 ready, int64 total) {
		progress(tr::ayu_PluginsDownloading(
			tr::now,
			lt_percent,
			QString::number(ready * 100 / std::max(total, int64(1)))));
	}, [=](const QString &error) {
		if (!error.isEmpty()) {
			Ui::Toast::Show((error == u"network"_q)
				? tr::ayu_PluginsDownloadFailed(tr::now)
				: (error == u"checksum"_q)
				? tr::ayu_PluginsDownloadBroken(tr::now)
				: tr::ayu_PluginsDownloadWrite(tr::now));
		}
		progress(QString());
		done(error.isEmpty());
	});
}

void ShowPluginBox(const QString &id) {
	Show(Box(PluginBox, id));
}

void ShowInstallFromFile(const QString &path) {
	auto file = QFile(path);
	const auto data = file.open(QIODevice::ReadOnly)
		? file.readAll()
		: QByteArray();
	auto metadata = AyuMetadata::ParsePlugin(path, data);
	const auto window = Core::App().activePrimaryWindow();
	const auto controller = window ? window->sessionController() : nullptr;
	if (metadata.id.isEmpty() || !controller) {
		Ui::Toast::Show(tr::ayu_PluginsBadFile(tr::now));
		return;
	}
	Ui::ShowPluginInfoBox(controller, path, std::move(metadata));
}

void AddInstallContent(
		not_null<Ui::GenericBox*> box,
		const QString &path,
		const AyuMetadata::PluginMetadata &metadata) {
	const auto layout = box->verticalLayout();
	const auto content = layout->add(object_ptr<Ui::VerticalLayout>(layout));
	const auto meta = Metadata{
		.id = metadata.id,
		.name = metadata.name,
		.description = metadata.description,
		.author = metadata.author,
		.version = metadata.version,
	};
	auto file = QFile(path);
	const auto source = file.open(QIODevice::ReadOnly)
		? file.readAll()
		: QByteArray();
	const auto trust = TrustFor(source, metadata.name, metadata.author);
	const auto refused = (trust.trust == Trust::Blocked)
		|| (trust.trust == Trust::Impostor);
	const auto close = [=] { box->closeBox(); };
	const auto resize = [=] {
		if (const auto width = box->width()) {
			layout->resizeToWidth(width);
		}
	};
	const auto message = [=](const QString &text) {
		content->clear();
		AddText(content, TextWithEntities{ text });
		resize();
	};
	const auto show = crl::guard(box, [=](std::optional<Verdict> verdict) {
		if (!verdict) {
			message(tr::ayu_PluginsCheckFailed(tr::now));
			SetWideButton(box, tr::lng_close(), close);
			return;
		}
		content->clear();
		AddTrust(content, trust);
		AddText(content, VerdictText(*verdict));
		if (verdict->verdict == u"unreadable"_q) {
			resize();
			SetWideButton(box, tr::lng_close(), close);
			return;
		}
		AddText(content, DesktopText(*verdict));
		AddText(content, PermissionsText(*verdict));
		AddText(
			content,
			{ tr::ayu_PluginsResponsibility(tr::now) },
			st::boxDividerLabel);
		resize();
		const auto install = [=] {
			SetEnabled(true);
			if (Install(meta, source, *verdict)) {
				Ui::Toast::Show(tr::ayu_PluginsInstalled(
					tr::now,
					lt_name,
					meta.name));
			} else {
				Ui::Toast::Show(tr::ayu_PluginsInstallFailed(tr::now));
			}
			box->closeBox();
		};
		const auto danger = (verdict->verdict == u"danger"_q);
		SetWideButton(
			box,
			danger
				? tr::ayu_PluginsInstallAnyway()
				: Find(meta.id)
				? tr::ayu_PluginsInstallUpdate()
				: tr::ayu_PluginsInstall(),
			[=] {
				if (!danger) {
					install();
					return;
				}
				Show(Ui::MakeConfirmBox({
					.text = tr::ayu_PluginsDangerSure(tr::now),
					.confirmed = crl::guard(box, [=](Fn<void()> close) {
						close();
						install();
					}),
					.confirmText = tr::ayu_PluginsInstallAnyway(),
					.confirmStyle = &st::attentionBoxButton,
				}));
			});
	});
	const auto check = crl::guard(box, [=] {
		message(tr::ayu_PluginsChecking(tr::now));
		SetWideButton(box, tr::lng_cancel(), close);
		Check(source, show);
	});
	if (path.endsWith(u".elyx"_q, Qt::CaseInsensitive)) {
		message(tr::ayu_PluginsDesktopNone(tr::now));
		SetWideButton(box, tr::lng_close(), close);
	} else if (refused) {
		AddTrust(content, trust);
		resize();
		SetWideButton(box, tr::lng_close(), close);
	} else if (!SandboxSupported()) {
		message(tr::ayu_PluginsUnsupported(tr::now));
		SetWideButton(box, tr::lng_close(), close);
	} else if (Accepted() && RuntimeReady()) {
		check();
	} else {
		message(RuntimeReady()
			? tr::ayu_PluginsNeedEnable(tr::now)
			: tr::ayu_PluginsNeedRuntime(
				tr::now,
				lt_size,
				RuntimeSizeText()));
		SetWideButton(box, tr::ayu_PluginsContinue(), [=] {
			EnsureReady(crl::guard(box, [=](const QString &status) {
				if (!status.isEmpty()) {
					message(status);
				}
			}), crl::guard(box, [=](bool ready) {
				if (ready) {
					check();
				}
			}));
		});
	}
}

} // namespace AyuPlugins
