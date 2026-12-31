// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

class HistoryItem;
class PeerData;

namespace Main {
class Session;
} // namespace Main

namespace AyuPlugins {

[[nodiscard]] int64 DialogIdFromPeer(PeerId id);
[[nodiscard]] PeerData *PeerFromDialogId(
	not_null<Main::Session*> session,
	int64 id);

[[nodiscard]] QJsonArray EntitiesToJson(const EntitiesInText &entities);
[[nodiscard]] TextWithEntities TextFromJson(
	const QString &text,
	const QJsonArray &entities);
[[nodiscard]] QJsonObject PeerToJson(not_null<PeerData*> peer);
[[nodiscard]] QJsonObject MessageToJson(
	not_null<HistoryItem*> item,
	int account);
[[nodiscard]] QJsonValue InputPeerToJson(
	not_null<PeerData*> peer,
	const QString &kind);

[[nodiscard]] QString EncodePrimes(const mtpPrime *data, int size);
[[nodiscard]] mtpBuffer DecodePrimes(const QString &data);
[[nodiscard]] bool HasServiceMessages(const mtpBuffer &data);

[[nodiscard]] bool RequestAllowed(mtpTypeId id);

} // namespace AyuPlugins
