// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/plugins/plugin_convert.h"

#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/stickers/data_custom_emoji.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QRegularExpression>

namespace AyuPlugins {
namespace {

struct EntityName {
	EntityType type;
	QString name;
};

const auto kEntityNames = std::vector<EntityName>{
	{ EntityType::Bold, u"bold"_q },
	{ EntityType::Italic, u"italic"_q },
	{ EntityType::Underline, u"underline"_q },
	{ EntityType::StrikeOut, u"strike"_q },
	{ EntityType::Spoiler, u"spoiler"_q },
	{ EntityType::Code, u"code"_q },
	{ EntityType::Pre, u"pre"_q },
	{ EntityType::CustomUrl, u"text_url"_q },
	{ EntityType::Blockquote, u"blockquote"_q },
	{ EntityType::CustomEmoji, u"custom_emoji"_q },
};

const auto kAllowedGroups = {
	u"messages."_q,
	u"channels."_q,
	u"contacts."_q,
	u"users."_q,
	u"updates."_q,
	u"photos."_q,
	u"help."_q,
	u"stickers."_q,
	u"stories."_q,
	u"folders."_q,
	u"chatlists."_q,
	u"langpack."_q,
	u"stats."_q,
	u"upload."_q,
};

const auto kAllowedAccount = {
	u"account.updateStatus"_q,
	u"account.updateProfile"_q,
	u"account.updateEmojiStatus"_q,
	u"account.getNotifySettings"_q,
	u"account.updateNotifySettings"_q,
	u"account.checkUsername"_q,
};

const auto kDeniedMethods = {
	u"messages.acceptUrlAuth"_q,
	u"messages.requestUrlAuth"_q,
	u"messages.requestWebView"_q,
	u"messages.requestSimpleWebView"_q,
	u"messages.requestMainWebView"_q,
	u"messages.requestAppWebView"_q,
	u"messages.prolongWebView"_q,
	u"messages.sendWebViewData"_q,
	u"messages.sendPaidReaction"_q,
	u"messages.initHistoryImport"_q,
	u"messages.startHistoryImport"_q,
	u"channels.deleteChannel"_q,
	u"channels.editCreator"_q,
	u"contacts.exportContactToken"_q,
	u"contacts.resetSaved"_q,
	u"photos.deletePhotos"_q,
};

[[nodiscard]] QString DocumentKind(not_null<DocumentData*> document) {
	return document->sticker()
		? u"sticker"_q
		: document->isVoiceMessage()
		? u"voice"_q
		: document->isVideoMessage()
		? u"round"_q
		: document->isGifv()
		? u"gif"_q
		: document->isSong()
		? u"music"_q
		: document->isVideoFile()
		? u"video"_q
		: u"file"_q;
}

[[nodiscard]] const base::flat_map<mtpTypeId, QString> &Methods() {
	static const auto result = [] {
		auto methods = base::flat_map<mtpTypeId, QString>();
		auto file = QFile(u":/plugins/api.tl"_q);
		if (!file.open(QIODevice::ReadOnly)) {
			return methods;
		}
		const auto text = QString::fromUtf8(file.readAll());
		const auto from = text.indexOf(u"---functions---"_q);
		if (from < 0) {
			return methods;
		}
		static const auto expression = QRegularExpression(
			u"^([\\w.]+)#([0-9a-f]+)"_q,
			QRegularExpression::MultilineOption);
		auto i = expression.globalMatch(text, from);
		while (i.hasNext()) {
			const auto match = i.next();
			methods.emplace(
				mtpTypeId(match.captured(2).toUInt(nullptr, 16)),
				match.captured(1));
		}
		return methods;
	}();
	return result;
}

} // namespace

int64 DialogIdFromPeer(PeerId id) {
	return peerIsUser(id)
		? int64(peerToUser(id).bare)
		: peerIsChat(id)
		? -int64(peerToChat(id).bare)
		: peerIsChannel(id)
		? -int64(peerToChannel(id).bare)
		: int64();
}

PeerData *PeerFromDialogId(not_null<Main::Session*> session, int64 id) {
	const auto &data = session->data();
	if (!id) {
		return nullptr;
	} else if (id > 0) {
		return data.peerLoaded(peerFromUser(UserId(id)));
	} else if (const auto channel = data.peerLoaded(
			peerFromChannel(ChannelId(-id)))) {
		return channel;
	}
	return data.peerLoaded(peerFromChat(ChatId(-id)));
}

QJsonArray EntitiesToJson(const EntitiesInText &entities) {
	auto result = QJsonArray();
	for (const auto &entity : entities) {
		const auto i = ranges::find(
			kEntityNames,
			entity.type(),
			&EntityName::type);
		if (i == end(kEntityNames)) {
			continue;
		}
		const auto quote = (entity.type() == EntityType::Blockquote);
		const auto emoji = (entity.type() == EntityType::CustomEmoji);
		result.push_back(QJsonObject{
			{ u"type"_q, i->name },
			{ u"offset"_q, entity.offset() },
			{ u"length"_q, entity.length() },
			{ u"data"_q, quote
				? QString()
				: emoji
				? QString::number(Data::ParseCustomEmojiData(entity.data()))
				: entity.data() },
			{ u"collapsed"_q, quote && !entity.data().isEmpty() },
		});
	}
	return result;
}

TextWithEntities TextFromJson(
		const QString &text,
		const QJsonArray &entities) {
	auto result = TextWithEntities{ text };
	for (const auto &value : entities) {
		const auto object = value.toObject();
		const auto offset = object.value(u"offset"_q).toInt();
		const auto length = object.value(u"length"_q).toInt();
		const auto i = ranges::find(
			kEntityNames,
			object.value(u"type"_q).toString(),
			&EntityName::name);
		if (i == end(kEntityNames)
			|| offset < 0
			|| length <= 0
			|| offset >= text.size()
			|| length > text.size() - offset) {
			continue;
		}
		auto data = object.value(u"data"_q).toString();
		if (i->type == EntityType::Blockquote) {
			data = object.value(u"collapsed"_q).toBool() ? u"1"_q : QString();
		} else if (i->type == EntityType::CustomEmoji) {
			data = Data::SerializeCustomEmojiId(DocumentId(data.toULongLong()));
		}
		result.entities.push_back(
			EntityInText(i->type, offset, length, data));
	}
	ranges::stable_sort(
		result.entities,
		ranges::less(),
		&EntityInText::offset);
	return result;
}

QJsonObject PeerToJson(not_null<PeerData*> peer) {
	auto result = QJsonObject{
		{ u"id"_q, qint64(DialogIdFromPeer(peer->id)) },
		{ u"username"_q, peer->username() },
	};
	if (const auto user = peer->asUser()) {
		result.insert(u"first_name"_q, user->firstName);
		result.insert(u"last_name"_q, user->lastName);
		result.insert(u"bot"_q, user->isBot());
		result.insert(u"premium"_q, user->isPremium());
		result.insert(u"self"_q, user->isSelf());
		result.insert(u"contact"_q, user->isContact());
		return result;
	}
	const auto channel = peer->asChannel();
	const auto chat = peer->asChat();
	result.insert(u"title"_q, peer->name());
	result.insert(u"channel"_q, channel != nullptr);
	result.insert(u"megagroup"_q, channel && channel->isMegagroup());
	result.insert(u"broadcast"_q, channel && channel->isBroadcast());
	result.insert(u"creator"_q, channel
		? channel->amCreator()
		: chat->amCreator());
	result.insert(u"members"_q, channel
		? channel->membersCount()
		: chat->count);
	return result;
}

QJsonObject MessageToJson(not_null<HistoryItem*> item, int account) {
	const auto &text = item->originalText();
	auto result = QJsonObject{
		{ u"account"_q, account },
		{ u"id"_q, qint64(item->id.bare) },
		{ u"dialog_id"_q, qint64(DialogIdFromPeer(item->history()->peer->id)) },
		{ u"sender_id"_q, qint64(DialogIdFromPeer(item->from()->id)) },
		{ u"date"_q, int(item->date()) },
		{ u"out"_q, item->out() },
		{ u"text"_q, text.text },
		{ u"entities"_q, EntitiesToJson(text.entities) },
		{ u"reply_to"_q, qint64(item->replyToId().bare) },
	};
	if (const auto media = item->media()) {
		if (media->photo()) {
			result.insert(u"photo"_q, true);
		} else if (const auto document = media->document()) {
			auto object = QJsonObject{
				{ u"kind"_q, DocumentKind(document) },
				{ u"name"_q, document->filename() },
				{ u"mime"_q, document->mimeString() },
				{ u"size"_q, qint64(document->size) },
				{ u"duration"_q, qint64(document->duration() / 1000) },
			};
			if (const auto song = document->song()) {
				object.insert(u"title"_q, song->title);
				object.insert(u"performer"_q, song->performer);
			}
			result.insert(u"document"_q, object);
		}
	}
	return result;
}

QJsonValue InputPeerToJson(not_null<PeerData*> peer, const QString &kind) {
	const auto encode = [](const auto &value) {
		auto buffer = mtpBuffer();
		value.write(buffer);
		return QJsonValue(EncodePrimes(buffer.constData(), buffer.size()));
	};
	if (kind == u"TL_inputUser"_q) {
		const auto user = peer->asUser();
		return user ? encode(user->inputUser()) : QJsonValue();
	} else if (kind == u"TL_inputChannel"_q) {
		const auto channel = peer->asChannel();
		return channel ? encode(channel->inputChannel()) : QJsonValue();
	}
	return encode(peer->input());
}

QString EncodePrimes(const mtpPrime *data, int size) {
	return QString::fromLatin1(QByteArray::fromRawData(
		reinterpret_cast<const char*>(data),
		size * int(sizeof(mtpPrime))).toBase64());
}

mtpBuffer DecodePrimes(const QString &data) {
	const auto bytes = QByteArray::fromBase64(data.toLatin1());
	auto result = mtpBuffer(bytes.size() / int(sizeof(mtpPrime)));
	if (!result.isEmpty()) {
		memcpy(
			result.data(),
			bytes.constData(),
			result.size() * sizeof(mtpPrime));
	}
	return result;
}

bool HasServiceMessages(const mtpBuffer &data) {
	constexpr auto kUser = mtpPrime(777000);
	for (auto i = 0; i + 2 < data.size(); ++i) {
		if (mtpTypeId(data[i]) == mtpc_peerUser
			&& data[i + 1] == kUser
			&& !data[i + 2]) {
			return true;
		}
	}
	return false;
}

bool RequestAllowed(mtpTypeId id) {
	const auto &methods = Methods();
	const auto i = methods.find(id);
	if (i == end(methods)) {
		return false;
	}
	const auto &name = i->second;
	return !ranges::contains(kDeniedMethods, name)
		&& (ranges::contains(kAllowedAccount, name)
			|| ranges::any_of(kAllowedGroups, [&](const QString &group) {
				return name.startsWith(group);
			}));
}

} // namespace AyuPlugins
