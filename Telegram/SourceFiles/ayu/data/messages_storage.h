// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/data/entities.h"

namespace Main {
class Session;
}

namespace AyuMessages {

enum class DeletedFilter {
	All,
	Media,
	Gifs,
	Voice,
	Rounds,
	Files,
};

void addEditedMessage(not_null<HistoryItem*> item);
[[nodiscard]] std::vector<AyuMessageBase> getEditedMessages(
	not_null<HistoryItem*> item,
	ID minId,
	ID maxId,
	int totalLimit);
[[nodiscard]] bool hasRevisions(not_null<HistoryItem*> item);
void removeEditedMessage(ID fakeId);

void addDeletedMessage(not_null<HistoryItem*> item);
[[nodiscard]] std::vector<AyuMessageBase> getDeletedMessages(
	not_null<PeerData*> peer,
	ID topicId,
	ID minId,
	ID maxId,
	int totalLimit,
	const QString &searchQuery = QString());
[[nodiscard]] std::vector<AyuMessageBase> getDeletedMessages(
	ID userId,
	ID dialogId,
	ID topicId,
	ID minId,
	ID maxId,
	int totalLimit,
	const std::string &searchQuery,
	DeletedFilter filter);
[[nodiscard]] bool hasDeletedMessages(not_null<PeerData*> peer, ID topicId);
void removeDeletedMessage(not_null<HistoryItem*> item);
void removeDeletedMessage(not_null<PeerData*> peer, ID messageId);
void clearDeletedMessages(not_null<PeerData*> peer, ID topicId);
[[nodiscard]] int countDeletedMessages(not_null<PeerData*> peer);
int clearDeletedMessagesInChannels(not_null<Main::Session*> session);

} // namespace AyuMessages
