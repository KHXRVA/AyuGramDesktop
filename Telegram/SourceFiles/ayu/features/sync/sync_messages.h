// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/features/sync/sync_protocol.h"

class HistoryItem;
class PeerData;

namespace Main {
class Session;
} // namespace Main

namespace AyuSync {

struct StoredMedia {
	QString path;
	bool known = false;
};

[[nodiscard]] QString ChatText(PeerId id);
[[nodiscard]] PeerId ChatFromText(const QString &text);

[[nodiscard]] std::optional<Event> MakeDeleted(
	not_null<HistoryItem*> item);
[[nodiscard]] std::optional<Event> MakeEdited(
	not_null<HistoryItem*> item);

[[nodiscard]] bool ApplyDeleted(
	not_null<Main::Session*> session,
	const Event &event);
void ApplyEdited(not_null<Main::Session*> session, const Event &event);

[[nodiscard]] StoredMedia FindMedia(
	not_null<Main::Session*> session,
	const QString &key);
[[nodiscard]] QString MediaTarget(
	not_null<Main::Session*> session,
	const QString &key);
void MediaSaved(
	not_null<Main::Session*> session,
	const QString &key,
	const QString &path);

} // namespace AyuSync
