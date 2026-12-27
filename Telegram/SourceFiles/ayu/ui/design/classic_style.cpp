// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/design/classic_style.h"

#include "ui/style/style_core_scale.h"
#include "styles/style_add_contact_box.h"
#include "styles/style_ayu_styles.h"
#include "styles/style_basic.h"
#include "styles/style_boxes.h"
#include "styles/style_calls.h"
#include "styles/style_channel_earn.h"
#include "styles/style_chat.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_choose_date_time.h"
#include "styles/style_color_editor.h"
#include "styles/style_compose_ai_box.h"
#include "styles/style_connection_box.h"
#include "styles/style_credits.h"
#include "styles/style_dialogs.h"
#include "styles/style_edit_peer_members.h"
#include "styles/style_editor.h"
#include "styles/style_giveaway.h"
#include "styles/style_info.h"
#include "styles/style_intro.h"
#include "styles/style_iv.h"
#include "styles/style_keys_legend.h"
#include "styles/style_layers.h"
#include "styles/style_media_player.h"
#include "styles/style_media_view.h"
#include "styles/style_passcode_box.h"
#include "styles/style_passport.h"
#include "styles/style_payments.h"
#include "styles/style_polls.h"
#include "styles/style_premium.h"
#include "styles/style_settings.h"
#include "styles/style_share_box.h"
#include "styles/style_stickers_box.h"
#include "styles/style_wallet.h"
#include "styles/style_widgets.h"
#include "styles/style_window.h"
#include "styles/style_window_lock_widgets.h"
#include "styles/style_window_main_menu.h"

#include <memory>

namespace AyuDesign {
namespace {

template <typename Field, typename Value>
void Set(const Field &field, const Value &value) {
	std::construct_at(const_cast<Field*>(&field), value);
}

} // namespace

void ApplyClassicStyle(int scale) {
	const auto px = [&](int value) {
		return style::ConvertScale(value, scale);
	};

	Set(st::buttonRadius, px(4));
	Set(st::roundShadowRadius8px, st::classicRoundShadow);
	Set(st::defaultMenuSeparator.padding, style::margins(0, px(5), 0, px(5)));
	Set(st::defaultMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::defaultMenu.separator, st::defaultMenuSeparator);
	Set(st::defaultPopupMenu.shadow, st::defaultBoxShadow);
	Set(st::defaultPopupMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::defaultPopupMenu.menu, st::defaultMenu);
	Set(st::defaultPopupMenu.radius, px(6));
	Set(st::defaultInputField.menu, st::defaultPopupMenu);
	Set(st::defaultMultiSelectSearchField.menu, st::defaultPopupMenu);
	Set(st::defaultMultiSelect.field, st::defaultMultiSelectSearchField);
	Set(st::defaultInnerDropdown.shadow, st::roundShadowRadius8px);
	Set(st::defaultDropdownMenu.wrap.shadow, st::roundShadowRadius8px);
	Set(st::defaultDropdownMenu.menu, st::defaultMenu);
	Set(st::menuWithIcons.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::menuWithIcons.itemIconPosition, style::point(px(15), px(5)));
	Set(st::menuWithIcons.separator, st::defaultMenuSeparator);
	Set(st::menuWithIconsAttention.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::menuWithIconsAttention.itemIconPosition, style::point(px(15), px(5)));
	Set(st::menuWithIconsAttention.separator, st::defaultMenuSeparator);
	Set(st::menuAttention.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::menuAttention.separator, st::defaultMenuSeparator);
	Set(st::popupMenuWithIcons.shadow, st::defaultBoxShadow);
	Set(st::popupMenuWithIcons.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::popupMenuWithIcons.menu, st::menuWithIcons);
	Set(st::popupMenuWithIcons.radius, px(6));
	Set(st::dropdownMenuWithIcons.wrap.shadow, st::roundShadowRadius8px);
	Set(st::dropdownMenuWithIcons.menu, st::menuWithIcons);
	Set(st::boxRadius, px(6));
	Set(st::boxRoundShadow, st::roundShadowRadius8px);
	Set(st::introCountry.menu, st::defaultPopupMenu);
	Set(st::introCountryCode.menu, st::defaultPopupMenu);
	Set(st::introPhone.menu, st::defaultPopupMenu);
	Set(st::introName, st::introCountry);
	Set(st::introPassword, st::introCountry);
	Set(st::confirmPhoneCodeField.menu, st::defaultPopupMenu);
	Set(st::newGroupDescription.menu, st::defaultPopupMenu);
	Set(st::supportInfoField.menu, st::defaultPopupMenu);
	Set(st::storyAudioSearchField.menu, st::defaultPopupMenu);
	Set(st::customBadgeField.menu, st::defaultPopupMenu);
	Set(st::scheduleDateField.menu, st::defaultPopupMenu);
	Set(st::muteBoxTimeField.menu, st::defaultPopupMenu);
	Set(st::foldersMenu.shadow, st::defaultBoxShadow);
	Set(st::foldersMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::foldersMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::foldersMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::foldersMenu.radius, px(6));
	Set(st::ownedStickerSetsMenu.shadow, st::defaultBoxShadow);
	Set(st::ownedStickerSetsMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::ownedStickerSetsMenu.menu, st::menuWithIcons);
	Set(st::ownedStickerSetsMenu.radius, px(6));
	Set(st::aiTonePromptField.menu, st::defaultPopupMenu);
	Set(st::setupChannelLink.menu, st::defaultPopupMenu);
	Set(st::paidReactChannelMenu.shadow, st::defaultBoxShadow);
	Set(st::paidReactChannelMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::paidReactChannelMenu.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::paidReactChannelMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::paidReactChannelMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::paidReactChannelMenu.radius, px(6));
	Set(st::starrefPopupMenu.shadow, st::defaultBoxShadow);
	Set(st::starrefPopupMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::starrefPopupMenu.menu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::starrefPopupMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::starrefPopupMenu.radius, px(6));
	Set(st::whoSentItem.separator, st::defaultMenuSeparator);
	Set(st::defaultTabbedSearchField.menu, st::defaultPopupMenu);
	Set(st::defaultTabbedSearch.field, st::defaultTabbedSearchField);
	Set(st::defaultEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::defaultEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::defaultEmojiPan.search, st::defaultTabbedSearch);
	Set(st::statusEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::statusEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::statusEmojiPan.search, st::defaultTabbedSearch);
	Set(st::backgroundEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::backgroundEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::backgroundEmojiPan.search, st::defaultTabbedSearch);
	Set(st::emojiSuggestionsDropdown.shadow, st::roundShadowRadius8px);
	Set(st::defaultEmojiSuggestions.dropdown, st::emojiSuggestionsDropdown);
	Set(st::userpicBuilderEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::userpicBuilderEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::userpicBuilderEmojiPan.search.field, st::defaultTabbedSearchField);
	Set(st::reactPanelEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::reactPanelEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::reactPanelEmojiPan.search.field, st::defaultTabbedSearchField);
	Set(st::historyContactStatusButton.bgColor, st::historyComposeButtonBg);
	Set(st::historyContactStatusButton.overBgColor, st::historyComposeButtonBg);
	Set(st::historyContactStatusButton.radius, 0);
	Set(st::historyContactStatusBlock.bgColor, st::historyComposeButtonBg);
	Set(st::historyContactStatusBlock.overBgColor, st::historyComposeButtonBg);
	Set(st::historyContactStatusBlock.radius, 0);
	Set(st::historyComposeField.menu, st::defaultPopupMenu);
	Set(st::defaultRecordBarLive.menu.shadow, st::defaultBoxShadow);
	Set(st::defaultRecordBarLive.menu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::defaultRecordBarLive.menu.menu, st::menuWithIcons);
	Set(st::defaultRecordBarLive.menu.radius, px(6));
	Set(st::defaultRecordBarLive.field, st::historyComposeField);
	Set(st::defaultRecordBar.live, st::defaultRecordBarLive);
	Set(st::defaultComposeFilesField.menu, st::defaultPopupMenu);
	Set(st::defaultComposeFiles.caption, st::defaultComposeFilesField);
	Set(st::defaultComposeControls.field, st::historyComposeField);
	Set(st::defaultComposeControls.suggestions, st::defaultEmojiSuggestions);
	Set(st::defaultComposeControls.tabbed, st::defaultEmojiPan);
	Set(st::defaultComposeControls.record, st::defaultRecordBar);
	Set(st::defaultComposeControls.files, st::defaultComposeFiles);
	Set(st::defaultComposeControls.boxField, st::defaultInputField);
	Set(st::defaultReportBox.field, st::newGroupDescription);
	Set(st::editTagField.menu, st::defaultPopupMenu);
	Set(st::editStickerSetNameField.menu, st::defaultPopupMenu);
	Set(st::dialogsRowHeight, px(62));
	Set(st::defaultDialogRow.height, px(62));
	Set(st::defaultDialogRow.padding, style::margins(px(10), px(8), px(10), px(8)));
	Set(st::defaultDialogRow.photoSize, px(46));
	Set(st::defaultDialogRow.nameLeft, px(68));
	Set(st::defaultDialogRow.nameTop, px(10));
	Set(st::defaultDialogRow.textLeft, px(68));
	Set(st::defaultDialogRow.textTop, px(34));
	Set(st::communityRequestableListItem.height, px(62));
	Set(st::communityRequestableListItem.photoPosition, style::point(px(10), px(8)));
	Set(st::communityRequestableListItem.namePosition, style::point(px(68), px(10)));
	Set(st::communityRequestableListItem.statusPosition, style::point(px(68), px(34)));
	Set(st::communityRequestableListItem.photoSize, px(46));
	Set(st::communityRequestableList.item, st::communityRequestableListItem);
	Set(st::taggedDialogRow.height, px(72));
	Set(st::taggedDialogRow.padding, style::margins(px(10), px(8), px(10), px(8)));
	Set(st::taggedDialogRow.photoSize, px(46));
	Set(st::taggedDialogRow.nameLeft, px(68));
	Set(st::taggedDialogRow.nameTop, px(10));
	Set(st::taggedDialogRow.textLeft, px(68));
	Set(st::taggedDialogRow.textTop, px(30));
	Set(st::taggedDialogRow.tagTop, px(52));
	Set(st::forumDialogRow.height, px(80));
	Set(st::forumDialogRow.padding, style::margins(px(10), px(8), px(10), px(8)));
	Set(st::forumDialogRow.photoSize, px(46));
	Set(st::forumDialogRow.nameLeft, px(68));
	Set(st::forumDialogRow.nameTop, px(10));
	Set(st::forumDialogRow.textLeft, px(68));
	Set(st::forumDialogRow.textTop, px(32));
	Set(st::taggedForumDialogRow.height, px(96));
	Set(st::taggedForumDialogRow.padding, style::margins(px(10), px(8), px(10), px(8)));
	Set(st::taggedForumDialogRow.photoSize, px(46));
	Set(st::taggedForumDialogRow.nameLeft, px(68));
	Set(st::taggedForumDialogRow.nameTop, px(10));
	Set(st::taggedForumDialogRow.textLeft, px(68));
	Set(st::taggedForumDialogRow.textTop, px(32));
	Set(st::taggedForumDialogRow.tagTop, px(77));
	Set(st::communityInfoDialogRow.height, px(62));
	Set(st::communityInfoDialogRow.photoSize, px(46));
	Set(st::communityInfoDialogRow.nameTop, px(10));
	Set(st::communityInfoDialogRow.textTop, px(34));
	Set(st::communityInfoTaggedDialogRow.height, px(72));
	Set(st::communityInfoTaggedDialogRow.photoSize, px(46));
	Set(st::communityInfoTaggedDialogRow.nameTop, px(10));
	Set(st::communityInfoTaggedDialogRow.textTop, px(30));
	Set(st::communityInfoTaggedDialogRow.tagTop, px(52));
	Set(st::communityInfoForumDialogRow.height, px(80));
	Set(st::communityInfoForumDialogRow.photoSize, px(46));
	Set(st::communityInfoForumDialogRow.nameTop, px(10));
	Set(st::communityInfoForumDialogRow.textTop, px(32));
	Set(st::communityInfoTaggedForumDialogRow.height, px(96));
	Set(st::communityInfoTaggedForumDialogRow.photoSize, px(46));
	Set(st::communityInfoTaggedForumDialogRow.nameTop, px(10));
	Set(st::communityInfoTaggedForumDialogRow.textTop, px(32));
	Set(st::communityInfoTaggedForumDialogRow.tagTop, px(77));
	Set(st::communityInfoRequestableListItem.height, px(62));
	Set(st::communityInfoRequestableListItem.photoSize, px(46));
	Set(st::communityInfoRequestableList.item, st::communityInfoRequestableListItem);
	Set(st::dialogsFilter.menu, st::defaultPopupMenu);
	Set(st::dialogsSearchInMenu.shadow, st::defaultBoxShadow);
	Set(st::dialogsSearchInMenu.menu, st::menuWithIcons);
	Set(st::recentPeersItem.button.textBg, st::contactsBg);
	Set(st::recentPeersList.item, st::recentPeersItem);
	Set(st::recentPeersSpecialName.button.textBg, st::contactsBg);
	Set(st::msgMargin, style::margins(px(16), px(6), px(56), px(2)));
	Set(st::reactionMenu.shadow, st::defaultBoxShadow);
	Set(st::reactionMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::reactionMenu.menu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::reactionMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::reactionMenu.radius, px(6));
	Set(st::membersInnerDropdown.shadow, st::roundShadowRadius8px);
	Set(st::popupMenuExpandedSeparator.shadow, st::defaultBoxShadow);
	Set(st::popupMenuExpandedSeparator.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::popupMenuExpandedSeparator.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::popupMenuExpandedSeparator.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::popupMenuExpandedSeparator.radius, px(6));
	Set(st::whoReadMenu.shadow, st::defaultBoxShadow);
	Set(st::whoReadMenu.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::whoReadMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::whoReadMenu.radius, px(6));
	Set(st::reactionsTabs.field, st::defaultMultiSelectSearchField);
	Set(st::searchInChatMultiSelect.bg, st::boxSearchBg);
	Set(st::searchInChatMultiSelect.field, st::defaultMultiSelectSearchField);
	Set(st::searchInChatPeerListItem.height, px(62));
	Set(st::searchInChatPeerList.item, st::searchInChatPeerListItem);
	Set(st::historySponsorInfoMenu.shadow, st::defaultBoxShadow);
	Set(st::historySponsorInfoMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::historySponsorInfoMenu.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::historySponsorInfoMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::historySponsorInfoMenu.radius, px(6));
	Set(st::repliesComposeControls.field, st::historyComposeField);
	Set(st::repliesComposeControls.suggestions, st::defaultEmojiSuggestions);
	Set(st::repliesComposeControls.tabbed, st::defaultEmojiPan);
	Set(st::repliesComposeControls.record, st::defaultRecordBar);
	Set(st::repliesComposeControls.files, st::defaultComposeFiles);
	Set(st::repliesComposeControls.boxField, st::defaultInputField);
	Set(st::previewMenu.shadow, st::defaultBoxShadow);
	Set(st::previewMenu.menu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::previewMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::previewMenu.radius, px(6));
	Set(st::factcheckField.menu, st::defaultPopupMenu);
	Set(st::saveMusicInfoMenu.separator, st::defaultMenuSeparator);
	Set(st::infoMediaSearch.field, st::defaultMultiSelectSearchField);
	Set(st::infoLayerMediaSearch.field, st::defaultMultiSelectSearchField);
	Set(st::infoTopBarSearchRow.field, st::defaultMultiSelectSearchField);
	Set(st::infoTopBar.searchRow, st::infoTopBarSearchRow);
	Set(st::infoLayerTopBar.searchRow, st::infoTopBarSearchRow);
	Set(st::infoLayerTopBar.radius, px(6));
	Set(st::infoMembersSearchField.menu, st::defaultPopupMenu);
	Set(st::manageGroupReactionsField.menu, st::defaultPopupMenu);
	Set(st::editPeerTitleField.menu, st::defaultPopupMenu);
	Set(st::editPeerDescription.menu, st::defaultPopupMenu);
	Set(st::inviteLinkCreditsField.menu, st::defaultPopupMenu);
	Set(st::shortInfoCover.radius, px(6));
	Set(st::collectionNameField.menu, st::defaultPopupMenu);
	Set(st::peerQrEmojiPan.menu, st::popupMenuWithIcons);
	Set(st::peerQrEmojiPan.menuAttention, st::menuWithIconsAttention);
	Set(st::peerQrEmojiPan.search.field, st::defaultTabbedSearchField);
	Set(st::windowTitleMenu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::windowTitleMenu.separator, st::defaultMenuSeparator);
	Set(st::windowTitlePopup.shadow, st::defaultBoxShadow);
	Set(st::windowTitlePopup.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::windowTitlePopup.menu, st::windowTitleMenu);
	Set(st::windowTitlePopup.radius, px(6));
	Set(st::notifyReplyArea.menu, st::defaultPopupMenu);
	Set(st::mainMenuButton.textBg, st::windowBg);
	Set(st::mainMenuAddAccountButton.textBg, st::windowBg);
	Set(st::createThemeLink.menu, st::defaultPopupMenu);
	Set(st::windowFiltersButton.textBg, st::sideBarBg);
	Set(st::windowFiltersButtonTextOnly.textBg, st::sideBarBg);
	Set(st::windowFiltersButtonIconsOnly.textBg, st::sideBarBg);
	Set(st::windowFiltersMainMenu.textBg, st::sideBarBg);
	Set(st::windowFilterNameInput.menu, st::defaultPopupMenu);
	Set(st::windowFeeItem.separator, st::defaultMenuSeparator);
	Set(st::settingLocalPasscodeInputField.menu, st::defaultPopupMenu);
	Set(st::settingsBio.menu, st::defaultPopupMenu);
	Set(st::settingsDeviceName.menu, st::defaultPopupMenu);
	Set(st::settingsChatbotsUsername.menu, st::defaultPopupMenu);
	Set(st::settingsLocationAddress.menu, st::defaultPopupMenu);
	Set(st::settingsAddReplyField.menu, st::defaultPopupMenu);
	Set(st::settingsChatIntroField.menu, st::defaultPopupMenu);
	Set(st::settingsChatLinkField.menu, st::defaultPopupMenu);
	Set(st::callRatingComment.menu, st::defaultPopupMenu);
	Set(st::groupCallMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallFinishMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallPopupMenu.shadow, st::defaultBoxShadow);
	Set(st::groupCallPopupMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::groupCallPopupMenu.menu, st::groupCallMenu);
	Set(st::groupCallPopupMenu.radius, px(6));
	Set(st::groupCallPopupMenuWithIcons.shadow, st::defaultBoxShadow);
	Set(st::groupCallPopupMenuWithIcons.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::groupCallPopupMenuWithIcons.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::groupCallPopupMenuWithIcons.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::groupCallPopupMenuWithIcons.radius, px(6));
	Set(st::groupCallPopupMenuWithVolume.shadow, st::defaultBoxShadow);
	Set(st::groupCallPopupMenuWithVolume.menu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallPopupMenuWithVolume.radius, px(6));
	Set(st::groupCallPopupVolumeMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallPopupCoverMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallPopupMenuWithCover.shadow, st::defaultBoxShadow);
	Set(st::groupCallPopupMenuWithCover.menu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallPopupMenuWithCover.radius, px(6));
	Set(st::callDeviceSelectionMenu.shadow, st::defaultBoxShadow);
	Set(st::callDeviceSelectionMenu.radius, px(6));
	Set(st::groupCallDropdownMenu.menu, st::groupCallMenu);
	Set(st::groupCallMultiSelect.field.menu, st::groupCallPopupMenu);
	Set(st::groupCallField.menu, st::groupCallPopupMenu);
	Set(st::groupCallShareBoxComment.menu, st::groupCallPopupMenu);
	Set(st::groupCallScheduleDateField.menu, st::groupCallPopupMenu);
	Set(st::groupCallScheduleTimeField.menu, st::groupCallPopupMenu);
	Set(st::groupCallVolumeSettings.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::groupCallLinkPreview.menu, st::defaultPopupMenu);
	Set(st::groupCallUnlockField.menu, st::groupCallPopupMenu);
	Set(st::botEarnInputField.menu, st::defaultPopupMenu);
	Set(st::scheduleTimeField.menu, st::defaultPopupMenu);
	Set(st::notesFieldWithEmoji.menu, st::defaultPopupMenu);
	Set(st::createBotUsernameField.menu, st::defaultPopupMenu);
	Set(st::botInfoField.menu, st::defaultPopupMenu);
	Set(st::botInfoLanguageMenu.shadow, st::defaultBoxShadow);
	Set(st::botInfoLanguageMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::botInfoLanguageMenu.menu, st::menuWithIcons);
	Set(st::botInfoLanguageMenu.radius, px(6));
	Set(st::colorValueInput.menu, st::defaultPopupMenu);
	Set(st::colorResultInput.menu, st::defaultPopupMenu);
	Set(st::aiToneNameField.menu, st::defaultPopupMenu);
	Set(st::connectionHostInputField.menu, st::defaultPopupMenu);
	Set(st::connectionPortInputField.menu, st::defaultPopupMenu);
	Set(st::connectionUserInputField.menu, st::defaultPopupMenu);
	Set(st::connectionPasswordInputField.menu, st::defaultPopupMenu);
	Set(st::giftBoxResaleFilter.shadow, st::defaultBoxShadow);
	Set(st::giftBoxResaleFilter.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::giftBoxResaleFilter.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::giftBoxResaleFilter.menu.separator, st::defaultMenuSeparator);
	Set(st::giftBoxResaleFilter.radius, px(6));
	Set(st::giftBoxTextField.menu, st::defaultPopupMenu);
	Set(st::mediaPlayerMenu.wrap.shadow, st::roundShadowRadius8px);
	Set(st::mediaPlayerMenu.menu, st::defaultMenu);
	Set(st::mediaPlayerSpeedMenuInner.itemIconPosition, style::point(px(15), px(5)));
	Set(st::mediaPlayerSpeedMenu.dropdown.wrap.shadow, st::roundShadowRadius8px);
	Set(st::mediaPlayerSpeedMenu.dropdown.menu, st::mediaPlayerSpeedMenuInner);
	Set(st::mediaPlayerSpeedMenu.qualityMenu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::mediaPlayerSpeedButton.menu, st::mediaPlayerSpeedMenu);
	Set(st::mediaPlayerOrderMenu.separator, st::defaultMenuSeparator);
	Set(st::mediaPlayerOrderMenuActive.separator, st::defaultMenuSeparator);
	Set(st::mediaviewMenuSeparator.padding, style::margins(0, px(5), 0, px(5)));
	Set(st::mediaviewMenu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::mediaviewMenu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::mediaviewMenu.separator, st::mediaviewMenuSeparator);
	Set(st::mediaviewPopupMenu.shadow, st::defaultBoxShadow);
	Set(st::mediaviewPopupMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::mediaviewPopupMenu.menu, st::mediaviewMenu);
	Set(st::mediaviewPopupMenu.radius, px(6));
	Set(st::mediaviewSponsorInfoMenu.shadow, st::defaultBoxShadow);
	Set(st::mediaviewSponsorInfoMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::mediaviewSponsorInfoMenu.menu, st::mediaviewMenu);
	Set(st::mediaviewSponsorInfoMenu.radius, px(6));
	Set(st::mediaviewDropdownMenu.menu, st::mediaviewMenu);
	Set(st::mediaviewSpeedMenuInner.itemIconPosition, style::point(px(15), px(5)));
	Set(st::mediaviewSpeedMenu.dropdown.menu, st::mediaviewSpeedMenuInner);
	Set(st::mediaviewSpeedMenu.qualityMenu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::mediaviewSpeedButton.menu, st::mediaviewSpeedMenu);
	Set(st::storiesMenuSeparator, st::mediaviewMenuSeparator);
	Set(st::storiesMenu.itemPadding, style::margins(px(17), px(8), px(17), px(7)));
	Set(st::storiesMenu.separator, st::storiesMenuSeparator);
	Set(st::storiesPopupMenu.shadow, st::defaultBoxShadow);
	Set(st::storiesPopupMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::storiesPopupMenu.menu, st::storiesMenu);
	Set(st::storiesPopupMenu.radius, px(6));
	Set(st::storiesMenuWithIcons, st::mediaviewMenu);
	Set(st::storiesPopupMenuWithIcons.shadow, st::defaultBoxShadow);
	Set(st::storiesPopupMenuWithIcons.menu, st::storiesMenuWithIcons);
	Set(st::storiesPopupMenuWithIcons.radius, px(6));
	Set(st::storiesMenuWithIconsAttention.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::storiesMenuWithIconsAttention.itemIconPosition, style::point(px(15), px(5)));
	Set(st::storiesMenuWithIconsAttention.separator, st::mediaviewMenuSeparator);
	Set(st::storiesEmojiTabbedSearch.field.menu, st::defaultPopupMenu);
	Set(st::storiesEmojiPan.menu, st::storiesPopupMenuWithIcons);
	Set(st::storiesEmojiPan.menuAttention, st::storiesMenuWithIconsAttention);
	Set(st::storiesEmojiPan.search, st::storiesEmojiTabbedSearch);
	Set(st::storiesBoxInputField.menu, st::storiesPopupMenu);
	Set(st::storiesCommentSentAt.separator, st::storiesMenuSeparator);
	Set(st::storiesComposeControls.field.menu, st::storiesPopupMenu);
	Set(st::storiesComposeControls.suggestions.dropdown.shadow, st::roundShadowRadius8px);
	Set(st::storiesComposeControls.tabbed, st::storiesEmojiPan);
	Set(st::storiesComposeControls.record.live.menu.shadow, st::defaultBoxShadow);
	Set(st::storiesComposeControls.record.live.menu.menu, st::storiesMenuWithIcons);
	Set(st::storiesComposeControls.record.live.menu.radius, px(6));
	Set(st::storiesComposeControls.record.live.field.menu, st::storiesPopupMenu);
	Set(st::storiesComposeControls.files.caption, st::storiesBoxInputField);
	Set(st::storiesComposeControls.boxField.menu, st::storiesPopupMenu);
	Set(st::storiesViewsMenu.shadow, st::defaultBoxShadow);
	Set(st::storiesViewsMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::storiesViewsMenu.menu.separator, st::mediaviewMenuSeparator);
	Set(st::mediaviewEmojiPan.menu, st::storiesPopupMenuWithIcons);
	Set(st::mediaviewEmojiPan.menuAttention, st::storiesMenuWithIconsAttention);
	Set(st::mediaviewEmojiPan.search.field.menu, st::defaultPopupMenu);
	Set(st::storiesReactionsPan.menu, st::storiesPopupMenuWithIcons);
	Set(st::storiesReactionsPan.menuAttention, st::storiesMenuWithIconsAttention);
	Set(st::storiesReactionsPan.search.field.menu, st::defaultPopupMenu);
	Set(st::storiesReportBox.field.menu, st::storiesPopupMenu);
	Set(st::storiesSendStoryBoxStyle.multiSelect, st::groupCallMultiSelect);
	Set(st::photoEditorCropRatioMenu.shadow, st::defaultBoxShadow);
	Set(st::photoEditorCropRatioMenu.scrollPadding, style::margins(0, px(8), 0, px(8)));
	Set(st::photoEditorCropRatioMenu.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::photoEditorCropRatioMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::photoEditorCropRatioMenu.menu.separator, st::mediaviewMenuSeparator);
	Set(st::photoEditorCropRatioMenu.radius, px(6));
	Set(st::photoEditorKeysMenu.shadow, st::defaultBoxShadow);
	Set(st::photoEditorKeysMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::photoEditorKeysMenu.menu.separator, st::mediaviewMenuSeparator);
	Set(st::photoEditorKeysMenu.radius, px(6));
	Set(st::photoEditorMediaMenu.shadow, st::defaultBoxShadow);
	Set(st::photoEditorMediaMenu.menu.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::photoEditorMediaMenu.menu.itemIconPosition, style::point(px(15), px(5)));
	Set(st::photoEditorMediaMenu.menu.separator, st::mediaviewMenuSeparator);
	Set(st::photoEditorMediaMenu.radius, px(6));
	Set(st::photoEditorAudioVolumeItem.itemPadding, style::margins(px(54), px(8), px(17), px(8)));
	Set(st::photoEditorAudioVolumeItem.itemIconPosition, style::point(px(15), px(5)));
	Set(st::photoEditorAudioVolumeItem.separator, st::mediaviewMenuSeparator);
	Set(st::videoTimelineDurationField.menu, st::defaultPopupMenu);
	Set(st::storyCaptionField.menu, st::storiesPopupMenu);
	Set(st::giveawayGiftCodeCountrySelect.field, st::defaultMultiSelectSearchField);
	Set(st::giveawayGiftCodeAdditionalField.menu, st::defaultPopupMenu);
	Set(st::ivEditorSearchMultiSelect.field, st::defaultMultiSelectSearchField);
	Set(st::ivEditorInputField.menu, st::defaultPopupMenu);
	Set(st::ivFormulaSourceField.menu, st::defaultPopupMenu);
	Set(st::keysLegendMenu.shadow, st::defaultBoxShadow);
	Set(st::keysLegendMenu.menu.separator, st::defaultMenuSeparator);
	Set(st::keysLegendMenu.radius, px(6));
	Set(st::autolockDateField.menu, st::defaultPopupMenu);
	Set(st::autolockTimeField.menu, st::defaultPopupMenu);
	Set(st::passportDetailsField.menu, st::defaultPopupMenu);
	Set(st::passportDetailsDateField.menu, st::defaultPopupMenu);
	Set(st::passportContactField.menu, st::defaultPopupMenu);
	Set(st::paymentsField, st::defaultInputField);
	Set(st::paymentsMoneyField.menu, st::defaultPopupMenu);
	Set(st::botWebViewMenu.shadow, st::defaultBoxShadow);
	Set(st::botWebViewMenu.scrollPadding, style::margins(0, px(5), 0, px(5)));
	Set(st::botWebViewMenu.menu, st::menuWithIcons);
	Set(st::botWebViewMenu.radius, px(6));
	Set(st::historyPollAddOptionField.menu, st::defaultPopupMenu);
	Set(st::createPollField.menu, st::defaultPopupMenu);
	Set(st::createPollOptionField.menu, st::defaultPopupMenu);
	Set(st::createPollOptionFieldPremium.menu, st::defaultPopupMenu);
	Set(st::createPollSolutionField.menu, st::defaultPopupMenu);
	Set(st::createPollLinkUrlField.menu, st::defaultPopupMenu);
	Set(st::createTodoOptionField.menu, st::defaultPopupMenu);
	Set(st::pollDescriptionField.menu, st::defaultPopupMenu);
	Set(st::pollMediaField.menu, st::defaultPopupMenu);
	Set(st::shareComment.menu, st::defaultPopupMenu);
	Set(st::groupStickersField.menu, st::defaultPopupMenu);
	Set(st::walletSendAddressField.menu, st::defaultPopupMenu);
	Set(st::walletSendField.menu, st::defaultPopupMenu);
	Set(st::walletSendUserAmountField.menu, st::defaultPopupMenu);
	Set(st::walletCommentField.menu, st::defaultPopupMenu);
	Set(st::walletSendConfirmCommentField.menu, st::defaultPopupMenu);
	Set(st::walletImportField.menu, st::defaultPopupMenu);
	Set(st::walletBackupQuizField.menu, st::defaultPopupMenu);
	Set(st::walletCollectibleCommentField.menu, st::defaultPopupMenu);
	Set(st::passcodeInput.menu, st::defaultPopupMenu);
	Set(st::mainMenu.separator, st::defaultMenuSeparator);
	Set(st::webLookSend, st::historySend);
	Set(st::webLookRecordBar, st::defaultRecordBar);
	Set(st::webLookAttachEmoji, st::historyAttachEmoji);
	Set(st::webLookComposeField, st::historyComposeField);
	Set(st::webLookComposeButton, st::historyComposeButton);
	Set(st::webLookUnblock, st::historyUnblock);
	Set(st::webLookComposeControls, st::defaultComposeControls);
	Set(st::glassWindowTitle, st::defaultWindowTitle);
	Set(st::webLookMargin, 0);
	Set(st::webLookGap, 0);
	Set(st::webLookRadius, 0);
	Set(st::webLookPill, 0);
	Set(st::webLookSendGap, 0);
	Set(st::webLookComposeRadius, 0);
	Set(st::webLookPinnedSkip, 0);
	Set(st::dialogsRowRadius, 0);
	Set(st::dialogsRowMargin, style::margins(0, 0, 0, 0));
	Set(st::webLookBarShadow, st::lineWidth);
}

} // namespace AyuDesign
