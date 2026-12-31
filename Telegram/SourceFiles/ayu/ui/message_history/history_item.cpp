// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/message_history/history_item.h"

#include "api/api_text_entities.h"
#include "ayu/data/deleted_media.h"
#include "ayu/data/entities.h"
#include "ayu/ui/message_history/history_inner.h"
#include "ayu/utils/ayu_mapper.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_file_origin.h"
#include "data/data_forum_topic.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/view/history_view_element.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "ui/text/text_utilities.h"
#include "ui/basic_click_handlers.h"

namespace MessageHistory {

OwnedItem::OwnedItem(std::nullptr_t) {
}

OwnedItem::OwnedItem(
	not_null<HistoryView::ElementDelegate*> delegate,
	not_null<HistoryItem*> data)
: _data(data)
, _view(_data->createView(delegate)) {
}

OwnedItem::OwnedItem(OwnedItem &&other)
: _data(base::take(other._data))
, _view(base::take(other._view)) {
}

OwnedItem &OwnedItem::operator=(OwnedItem &&other) {
	if (this != &other) {
		// destroy() fires itemRemoved, so members must be updated first.
		const auto old = base::take(_data);
		_data = base::take(other._data);
		_view = base::take(other._view);
		if (old) {
			old->destroy();
		}
	}
	return *this;
}

OwnedItem::~OwnedItem() {
	clearView();
	if (_data) {
		_data->destroy();
	}
}

void OwnedItem::refreshView(
	not_null<HistoryView::ElementDelegate*> delegate) {
	_view = _data->createView(delegate);
}

void OwnedItem::clearView() {
	_view = nullptr;
}

void GenerateItems(
	not_null<HistoryView::ElementDelegate*> delegate,
	not_null<History*> history,
	const AyuMessageBase &message,
	bool useSentDate,
	Fn<void(OwnedItem item, TimeId sentDate, MsgId)> callback) {
	const auto owner = &history->owner();
	const auto from = [&]() -> PeerData* {
		if (const auto user = owner->userLoaded(message.fromId)) {
			return user;
		} else if (const auto channel = owner->channelLoaded(message.fromId)) {
			return channel;
		}
		return owner->chatLoaded(message.fromId);
	}();
	const auto date = (useSentDate && message.date > 0)
		? TimeId(message.date)
		: TimeId(message.entityCreateDate);
	const auto addPart = [&](
			not_null<HistoryItem*> item,
			TimeId sentDate = 0,
			MsgId realId = MsgId()) {
		return callback(OwnedItem(delegate, item), sentDate, realId);
	};

	const auto makeFields = [&] {
		auto flags = MessageFlags(MessageFlag::AdminLogEntry);
		if (from) {
			flags |= MessageFlag::HasFromId;
		} else {
			flags |= MessageFlag::HasPostAuthor;
		}
		if (!message.postAuthor.empty()) {
			flags |= MessageFlag::HasPostAuthor;
		}
		return HistoryItemCommonFields{
			.id = history->nextNonHistoryEntryId(),
			.flags = flags,
			.from = from ? from->id : PeerId(),
			.date = date,
			.postAuthor = !message.postAuthor.empty()
				? QString::fromStdString(message.postAuthor)
				: from
				? QString()
				: u"unknown user: %1"_q.arg(message.fromId),
		};
	};
	const auto makeSimpleTextMessage = [&](TextWithEntities &&text) {
		return history->makeMessage(
			makeFields(),
			std::move(text),
			MTP_messageMediaEmpty());
	};

	const auto sentDate = (message.date != date) ? TimeId(message.date) : 0;
	const auto addSimpleTextMessage = [&](TextWithEntities &&text) {
		addPart(makeSimpleTextMessage(std::move(text)), sentDate);
	};

	auto textAndEntities = tr::marked(QString::fromStdString(message.text));
	const auto entities = AyuMapper::deserializeTextWithEntities(
		message.textEntities);
	textAndEntities.entities = Api::EntitiesFromMTP(
		&history->session(),
		entities.v);

	const auto session = &history->session();
	if (const auto photo = AyuMessages::restorePhoto(session, message)) {
		addPart(
			history->makeMessage(makeFields(), photo, textAndEntities),
			sentDate);
		return;
	} else if (const auto document = AyuMessages::restoreDocument(
			session,
			message)) {
		addPart(
			history->makeMessage(makeFields(), document, textAndEntities),
			sentDate);
		return;
	} else if (message.documentType != 0 && textAndEntities.text.isEmpty()) {
		textAndEntities = tr::marked(QString::fromUtf8("📎 ")
			+ tr::ayu_DeletedMediaUnavailable(tr::now));
	}
	addSimpleTextMessage(std::move(textAndEntities));
}

} // namespace MessageHistory
