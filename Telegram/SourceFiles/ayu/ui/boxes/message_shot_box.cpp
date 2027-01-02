// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/boxes/message_shot_box.h"

#include "ayu/ayu_settings.h"
#include "ayu/ui/boxes/theme_selector_box.h"
#include "ayu/ui/components/image_view.h"
#include "ayu/utils/telegram_helpers.h"
#include "boxes/abstract_box.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_session.h"
#include "data/data_todo_list.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "lang_auto.h"
#include "main/main_session.h"
#include "settings/settings_common.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/toast/toast.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"

#include "styles/style_ayu_styles.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"

#include <memory>
#include <QtGui/QClipboard>
#include <QFileDialog>
#include <QGuiApplication>

MessageShotBox::MessageShotBox(
	QWidget *parent,
	AyuFeatures::MessageShot::ShotConfig config)
: _config(std::move(config)) {
}

void MessageShotBox::prepare() {
	setupContent();
}

void MessageShotBox::setupContent() {
	_selectedPalette = AyuFeatures::MessageShot::getPersistedPalette();
	if (!_selectedPalette) {
		_selectedPalette = std::make_shared<style::palette>();
	}
	AyuFeatures::MessageShot::setPersistedPalette(_selectedPalette);

	AyuFeatures::MessageShot::ensureChatThemesRefreshed();

	auto &settings = AyuSettings::getInstance();
	auto &shotSettings = settings.messageShotSettings();
	const auto savedSimpleQuotesAndReplies = settings.simpleQuotesAndReplies();
	settings.setSimpleQuotesAndReplies(!shotSettings.showColorfulReplies());

	using namespace Settings;

	auto savedThemeApplyResult = AyuFeatures::MessageShot::SavedThemeApplyResult::Failed;
	const auto hasSavedTheme = shotSettings.embeddedThemeType() != -1
		|| shotSettings.cloudThemeId() != 0;
	if (hasSavedTheme) {
		savedThemeApplyResult = AyuFeatures::MessageShot::applySavedThemePalette(
			_selectedPalette,
			nullptr);
		if (savedThemeApplyResult != AyuFeatures::MessageShot::SavedThemeApplyResult::Failed) {
			_config.st = std::make_shared<Ui::ChatStyle>(_selectedPalette.get());
		} else {
			shotSettings.clearTheme();
			AyuFeatures::MessageShot::setPersistedBackground(std::nullopt);
			_config.st = AyuFeatures::MessageShot::makeWindowChatStyle(
				_config.controller);
		}
	}

	AyuFeatures::MessageShot::setShotConfig(_config);

	_config.controller->session().data().itemRemoved(
	) | rpl::filter([=](not_null<const HistoryItem*> item) {
		return ranges::any_of(_config.messages, [&](const auto &message) {
			return (message.get() == item.get());
		});
	}) | rpl::on_next([=] {
		closeBox();
	}, lifetime());

	setTitle(tr::ayu_MessageShotTopBarText());

	auto wrap = object_ptr<Ui::VerticalLayout>(this);
	const auto content = wrap.data();
	setInnerWidget(object_ptr<Ui::OverrideMargins>(this, std::move(wrap)));

	AddSubsectionTitle(content, tr::ayu_MessageShotPreview());

	const auto imageView = content->add(object_ptr<ImageView>(content));

	AddDivider(content);
	AddSkip(content);
	AddSubsectionTitle(content, tr::ayu_MessageShotPreferences());

	auto hasReactions = false;
	auto hasReplies = false;
	auto hasHeaderDecorations = false;
	auto hasSpoilers = false;
	for (const auto &item : _config.messages) {
		if (!hasReactions && !item->reactions().empty()) {
			hasReactions = true;
		}
		if (!hasReplies) {
			if (item->replyTo().replying()
				|| (item->media() && item->media()->webpage())) {
				hasReplies = true;
			}
		}
		if (!hasSpoilers) {
			for (const auto &entity : item->originalText().entities) {
				if (entity.type() == EntityType::Spoiler) {
					hasSpoilers = true;
					break;
				}
			}
			if (!hasSpoilers && item->media()) {
				if (item->media()->hasSpoiler()) {
					hasSpoilers = true;
				} else if (const auto todoList = item->media()->todolist()) {
					for (const auto &entity : todoList->title.entities) {
						if (entity.type() == EntityType::Spoiler) {
							hasSpoilers = true;
							break;
						}
					}
					if (!hasSpoilers) {
						for (const auto &task : todoList->items) {
							for (const auto &entity : task.text.entities) {
								if (entity.type() == EntityType::Spoiler) {
									hasSpoilers = true;
									break;
								}
							}
							if (hasSpoilers) {
								break;
							}
						}
					}
				}
			}
		}
		if (!hasHeaderDecorations) {
			const auto drawChannelBadge = [&] {
				if (item->isDiscussionPost()) {
					return true;
				} else if (item->author()->isMegagroup()) {
					if (const auto signedInfo = item->Get<HistoryMessageSigned>()) {
						if (!signedInfo->viaBusinessBot) {
							return false;
						}
					}
				}
				return item->history()->peer->isMegagroup()
					&& item->author()->isChannel()
					&& !item->out();
			}();

			auto badgeText = QString();
			if (item->isDiscussionPost()) {
				badgeText = tr::lng_channel_badge(tr::now);
			} else if (item->author()->isMegagroup()) {
				if (const auto signedInfo = item->Get<HistoryMessageSigned>()) {
					if (!signedInfo->viaBusinessBot) {
						badgeText = signedInfo->author;
					}
				}
			} else if (drawChannelBadge) {
				badgeText = tr::lng_channel_badge(tr::now);
			} else if (const auto chat = item->history()->peer->asChat()) {
				if (const auto user = item->author()->asUser()) {
					const auto rank = chat->memberRanks.find(peerToUser(user->id));
					if (rank != chat->memberRanks.end()) {
						badgeText = rank->second;
					}
				}
			} else if (const auto channel = item->history()->peer->asMegagroup()) {
				if (const auto user = item->author()->asUser()) {
					const auto info = channel->mgInfo.get();
					const auto userId = peerToUser(user->id);
					const auto isCreator = info && (info->creator == user);
					const auto isAdmin = info && info->admins.contains(userId);
					if (isCreator || isAdmin) {
						const auto rank = info->memberRanks.find(userId);
						if (rank != info->memberRanks.end()
							&& !rank->second.isEmpty()) {
							badgeText = rank->second;
						} else if (isCreator) {
							badgeText = tr::lng_owner_badge(tr::now);
						} else {
							badgeText = tr::lng_admin_badge(tr::now);
						}
					} else {
						badgeText = item->fromRank();
					}
				}
			}

			hasHeaderDecorations = drawChannelBadge
				|| !badgeText.isEmpty()
				|| (item->boostsApplied() > 0);
		}
		if (hasReactions
			&& hasReplies
			&& hasHeaderDecorations
			&& hasSpoilers) {
			break;
		}
	}

	const auto firstPreviewLatch = std::make_shared<TimedCountDownLatch>(1);
	const auto generation = content->lifetime().make_state<int>(0);
	const auto weak = base::make_weak(this);

	const auto boxWidth = content->lifetime().make_state<
		rpl::variable<int>>(0);
	const auto boxWidthFor = [](const QImage &image) {
		return image.width() / style::DevicePixelRatio()
			+ (st::boxPadding.left() + st::boxPadding.right()) * 4;
	};

	const auto updatePreview = [=] {
		const auto currentGeneration = ++(*generation);
		AyuFeatures::MessageShot::Make(this, _config, [=](
				const QImage &image,
				bool final) {
			if (!weak || currentGeneration != *generation) {
				return;
			}

			if (final || imageView->getImage().isNull()) {
				imageView->setImage(image);
				const auto needed = boxWidthFor(image);
				if (boxWidth->current() && boxWidth->current() < needed) {
					*boxWidth = needed;
				}
			}
			firstPreviewLatch->countDown();
		});
	};

	if (savedThemeApplyResult
			== AyuFeatures::MessageShot::SavedThemeApplyResult::AwaitingAsync) {
		AyuFeatures::MessageShot::subscribeToCloudThemeLoad(
			_config.controller,
			_selectedPalette,
			[=] {
				if (!weak) {
					return;
				}
				_config.st = std::make_shared<Ui::ChatStyle>(
					_selectedPalette.get());
				updatePreview();
			});
	}

	const auto selectedTheme
		= content->lifetime().make_state<rpl::variable<QString>>(
			AyuFeatures::MessageShot::resolveThemeName());

	AddButtonWithLabel(
		content,
		tr::ayu_MessageShotTheme(),
		selectedTheme->value(),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		AyuFeatures::MessageShot::setChoosingTheme(true);

		auto box = Box<ThemeSelectorBox>(_config.controller);
		box->paletteSelected(
		) | rpl::on_next([=](const style::palette &palette) {
			_selectedPalette->reset();
			_selectedPalette->load(palette.save());

			_config.st = std::make_shared<Ui::ChatStyle>(
				_selectedPalette.get());

			using namespace AyuFeatures::MessageShot;
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			const auto embedded = getSelectedFromDefault();
			const auto cloud = getSelectedFromCustom();
			if (cloud.has_value()) {
				const auto accountId
					= _config.controller->session().userId().bare;
				shot.setCloudTheme(
					accountId,
					cloud->id,
					cloud->accessHash,
					cloud->documentId,
					cloud->title);
				persistChosenBackground();
			} else if (embedded != Window::Theme::EmbeddedType(-1)) {
				const auto color = getSelectedColorFromDefault();
				shot.setEmbeddedTheme(
					static_cast<int>(embedded),
					color ? color->rgb() : 0);
				persistChosenBackground();
			} else {
				shot.clearTheme();
				setPersistedBackground(std::nullopt);
				_config.st = makeWindowChatStyle(_config.controller);
			}

			updatePreview();
		}, content->lifetime());

		box->themeNameChanged(
		) | rpl::on_next([=](const QString &name) {
			selectedTheme->force_assign(name);
		}, content->lifetime());

		box->boxClosing(
		) | rpl::on_next([=] {
			AyuFeatures::MessageShot::setChoosingTheme(false);
		}, content->lifetime());

		_config.controller->show(
			std::move(box),
			Ui::LayerOption::KeepOther);
	});

	const auto codeStyle = content->lifetime().make_state<
		rpl::variable<bool>>(shotSettings.shotStyle() == 2);
	const auto bubblesOnly = [&] {
		const auto wrap = content->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				content,
				object_ptr<Ui::VerticalLayout>(content)));
		wrap->toggleOn(codeStyle->value() | rpl::map([](bool code) {
			return !code;
		}));
		wrap->finishAnimating();
		return wrap->entity();
	};

	const auto addChoice = [&](
			not_null<Ui::VerticalLayout*> container,
			rpl::producer<QString> title,
			std::vector<QString> options,
			int initial,
			Fn<void(int)> apply) {
		const auto count = int(options.size());
		const auto selected = content->lifetime().make_state<
			rpl::variable<int>>(std::clamp(initial, 0, count - 1));
		const auto name = content->lifetime().make_state<
			rpl::variable<QString>>(rpl::duplicate(title));
		AddButtonWithLabel(
			container,
			std::move(title),
			selected->value() | rpl::map([=](int index) {
				return options[index];
			}),
			st::settingsButtonNoIcon
		)->addClickHandler([=] {
			_config.controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = name->value(),
					.options = options,
					.initialSelection = selected->current(),
					.callback = [=](int index) {
						apply(index);
						*selected = index;
						updatePreview();
					},
				});
			}), Ui::LayerOption::KeepOther);
		});
	};

	const auto addToggle = [&](
			not_null<Ui::VerticalLayout*> container,
			rpl::producer<QString> title,
			bool initial,
			Fn<void(bool)> apply) {
		const auto toggle = AddButtonWithIcon(
			container,
			std::move(title),
			st::settingsButtonNoIcon);
		toggle->toggleOn(
			rpl::single(initial)
		)->toggledValue(
		) | rpl::skip(1) | rpl::on_next([=](bool enabled) {
			apply(enabled);
			updatePreview();
		}, content->lifetime());
		return toggle;
	};

	addChoice(
		content,
		tr::ayu_MessageShotStyle(),
		{
			tr::ayu_MessageShotStyleClassic(tr::now),
			tr::ayu_MessageShotStyleCards(tr::now),
			tr::ayu_MessageShotStyleCode(tr::now),
		},
		shotSettings.shotStyle(),
		[=](int index) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setShotStyle(index);
			*codeStyle = (index == 2);
		});
	addChoice(
		content,
		tr::ayu_MessageShotGradient(),
		{
			tr::ayu_MessageShotGradientNone(tr::now),
			tr::ayu_MessageShotGradientPurple(tr::now),
			tr::ayu_MessageShotGradientOcean(tr::now),
			tr::ayu_MessageShotGradientSunset(tr::now),
			tr::ayu_MessageShotGradientMint(tr::now),
			tr::ayu_MessageShotGradientNight(tr::now),
			tr::ayu_MessageShotGradientPeach(tr::now),
			tr::ayu_MessageShotGradientPlain(tr::now),
			tr::ayu_MessageShotAvatarsHidden(tr::now),
		},
		shotSettings.gradientPreset(),
		[](int index) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setGradientPreset(index);
		});
	addChoice(
		bubblesOnly(),
		tr::ayu_MessageShotAvatars(),
		{
			tr::ayu_MessageShotAvatarsNormal(tr::now),
			tr::ayu_MessageShotAvatarsInitials(tr::now),
			tr::ayu_MessageShotAvatarsSolid(tr::now),
			tr::ayu_MessageShotAvatarsHidden(tr::now),
		},
		shotSettings.avatarMode(),
		[](int index) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setAvatarMode(index);
		});

	addToggle(
		content,
		tr::ayu_MessageShotShowBackground(),
		shotSettings.showBackground(),
		[](bool enabled) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setShowBackground(enabled);
		});

	addToggle(
		bubblesOnly(),
		tr::ayu_MessageShotBlurAvatars(),
		shotSettings.blurAvatars(),
		[](bool enabled) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setBlurAvatars(enabled);
		});

	addToggle(
		content,
		tr::ayu_MessageShotBlurNames(),
		shotSettings.blurNames(),
		[](bool enabled) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setBlurNames(enabled);
		});

	addToggle(
		content,
		tr::ayu_MessageShotUseUsernames(),
		shotSettings.useUsernames(),
		[](bool enabled) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setUseUsernames(enabled);
		});

	auto latestToggle = addToggle(
		content,
		tr::ayu_MessageShotShowDate(),
		shotSettings.showDate(),
		[](bool enabled) {
			auto &shot = AyuSettings::getInstance().messageShotSettings();
			shot.setShowDate(enabled);
		});

	if (hasReactions) {
		latestToggle = addToggle(
			bubblesOnly(),
			tr::ayu_MessageShotShowReactions(),
			shotSettings.showReactions(),
			[](bool enabled) {
				auto &shot = AyuSettings::getInstance().messageShotSettings();
				shot.setShowReactions(enabled);
			});
	}

	if (hasHeaderDecorations) {
		latestToggle = addToggle(
			bubblesOnly(),
			tr::ayu_MessageShotShowHeaderDecorations(),
			shotSettings.showHeaderDecorations(),
			[](bool enabled) {
				auto &shot = AyuSettings::getInstance().messageShotSettings();
				shot.setShowHeaderDecorations(enabled);
			});
	}

	if (hasReplies) {
		latestToggle = addToggle(
			bubblesOnly(),
			tr::ayu_MessageShotShowColorfulReplies(),
			shotSettings.showColorfulReplies(),
			[=](bool enabled) {
				auto &currentSettings = AyuSettings::getInstance();
				currentSettings.messageShotSettings().setShowColorfulReplies(
					enabled);
				currentSettings.setSimpleQuotesAndReplies(!enabled);

				_config.st = std::make_shared<Ui::ChatStyle>(
					_config.st.get());
			});
	}

	if (hasSpoilers) {
		latestToggle = addToggle(
			content,
			tr::ayu_MessageShotRevealSpoilers(),
			shotSettings.revealSpoilers(),
			[](bool enabled) {
				auto &shot = AyuSettings::getInstance().messageShotSettings();
				shot.setRevealSpoilers(enabled);
			});
	}

	AddSkip(content);

	addButton(tr::ayu_MessageShotSave(), [=] {
		const auto image = imageView->getImage();
		const auto path = QFileDialog::getSaveFileName(
			this,
			tr::lng_save_file(tr::now),
			QString(),
			u"*.png"_q);

		if (!path.isEmpty()) {
			image.save(path);
		}

		_tookShot = true;
		closeBox();
	});
	addButton(tr::ayu_MessageShotCopy(), [=] {
		QGuiApplication::clipboard()->setImage(imageView->getImage());
		_config.controller->showToast({
			.text = { tr::ayu_MessageShotCopiedToast(tr::now) },
			.iconLottie = u"toast/copy"_q,
			.iconLottieSize = st::toastLottieIconSize,
			.attach = RectPart::Top,
		});

		_tookShot = true;
		closeBox();
	});

	updatePreview();
	firstPreviewLatch->await(std::chrono::seconds(1));

	*boxWidth = boxWidthFor(imageView->getImage());

	boxClosing() | rpl::on_next([=] {
		AyuFeatures::MessageShot::resetCustomSelected();
		AyuFeatures::MessageShot::resetDefaultSelected();
		AyuFeatures::MessageShot::resetShotConfig();

		AyuSettings::getInstance().setSimpleQuotesAndReplies(
			savedSimpleQuotesAndReplies);
	}, content->lifetime());

	boxWidth->value() | rpl::on_next([=](int width) {
		content->resizeToWidth(width);
	}, content->lifetime());
	rpl::combine(
		boxWidth->value(),
		content->heightValue()
	) | rpl::on_next([=](int width, int height) {
		setDimensions(width, height);
	}, content->lifetime());

	scrollToWidget(latestToggle);
}
