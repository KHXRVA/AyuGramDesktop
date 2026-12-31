// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/sync/sync_messages.h"

#include "ayu/ayu_settings.h"
#include "ayu/data/ayu_database.h"
#include "ayu/data/deleted_media.h"
#include "ayu/data/entities.h"
#include "ayu/data/messages_storage.h"
#include "ayu/utils/ayu_mapper.h"
#include "ayu/utils/telegram_helpers.h"
#include "base/unixtime.h"
#include "data/data_channel.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_photo.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/stickers/data_custom_emoji.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"
#include "storage/serialize_document.h"
#include "ui/image/image_location.h"
#include "ui/image/image_prepare.h"
#include "ui/text/text_entity.h"

#include <QtCore/QDataStream>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMimeDatabase>

namespace AyuSync {
namespace {

constexpr auto kMaxVersions = 10;
constexpr auto kSavedPhoto = int(AyuMessages::SavedMediaType::Photo);
constexpr auto kSavedDocument = int(AyuMessages::SavedMediaType::Document);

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
	{ EntityType::Url, u"url"_q },
	{ EntityType::CustomUrl, u"link"_q },
	{ EntityType::Email, u"email"_q },
	{ EntityType::Phone, u"phone"_q },
	{ EntityType::Hashtag, u"hashtag"_q },
	{ EntityType::Cashtag, u"cashtag"_q },
	{ EntityType::BotCommand, u"command"_q },
	{ EntityType::Mention, u"mention"_q },
	{ EntityType::MentionName, u"user"_q },
	{ EntityType::CustomEmoji, u"emoji"_q },
	{ EntityType::BankCard, u"card"_q },
	{ EntityType::Blockquote, u"quote"_q },
};

[[nodiscard]] QJsonArray EntitiesToJson(const EntitiesInText &entities) {
	auto result = QJsonArray();
	for (const auto &entity : entities) {
		const auto i = ranges::find(
			kEntityNames,
			entity.type(),
			&EntityName::type);
		if (i == end(kEntityNames)) {
			continue;
		}
		const auto &data = entity.data();
		auto object = QJsonObject{
			{ u"t"_q, i->name },
			{ u"o"_q, entity.offset() },
			{ u"l"_q, entity.length() },
		};
		if (entity.type() == EntityType::Blockquote && !data.isEmpty()) {
			object.insert(u"t"_q, u"quoteCollapsed"_q);
		} else if ((entity.type() == EntityType::Pre && !data.isEmpty())
			|| entity.type() == EntityType::CustomUrl) {
			object.insert(u"u"_q, data);
		} else if (entity.type() == EntityType::MentionName) {
			object.insert(u"id"_q, QString::number(
				TextUtilities::MentionNameDataToFields(data).userId));
		} else if (entity.type() == EntityType::CustomEmoji) {
			object.insert(u"id"_q, QString::number(
				Data::ParseCustomEmojiData(data)));
		}
		result.push_back(object);
	}
	return result;
}

[[nodiscard]] EntitiesInText EntitiesFromJson(
		not_null<Main::Session*> session,
		const QJsonArray &array,
		int length) {
	auto result = EntitiesInText();
	for (const auto &value : array) {
		const auto object = value.toObject();
		const auto offset = object.value(u"o"_q).toInt(-1);
		const auto size = object.value(u"l"_q).toInt();
		auto name = object.value(u"t"_q).toString();
		const auto collapsed = (name == u"quoteCollapsed"_q);
		if (collapsed) {
			name = u"quote"_q;
		}
		const auto i = ranges::find(kEntityNames, name, &EntityName::name);
		if (i == end(kEntityNames)
			|| offset < 0
			|| size <= 0
			|| offset >= length
			|| size > length - offset) {
			continue;
		}
		const auto id = object.value(u"id"_q).toString().toULongLong();
		auto data = object.value(u"u"_q).toString();
		if (i->type == EntityType::Blockquote) {
			data = collapsed ? u"1"_q : QString();
		} else if (i->type == EntityType::CustomEmoji) {
			if (!id) {
				continue;
			}
			data = Data::SerializeCustomEmojiId(DocumentId(id));
		} else if (i->type == EntityType::MentionName) {
			const auto user = session->data().userLoaded(UserId(id));
			if (!user) {
				continue;
			}
			data = TextUtilities::MentionNameDataFromFields({
				.selfId = session->userId().bare,
				.userId = id,
				.accessHash = user->accessHash(),
			});
		}
		result.push_back(EntityInText(i->type, offset, size, data));
	}
	ranges::stable_sort(result, ranges::less(), &EntityInText::offset);
	return result;
}

[[nodiscard]] ID BareUserId(not_null<Main::Session*> session) {
	return session->userId().bare & PeerId::kChatTypeMask;
}

[[nodiscard]] ID DialogId(PeerId peer) {
	const auto bare = ID(peer.value & PeerId::kChatTypeMask);
	return peerIsUser(peer) ? bare : -bare;
}

struct MessageId {
	PeerId peer = 0;
	int id = 0;
};

[[nodiscard]] MessageId ParseKey(const QString &key) {
	const auto parts = key.split(':');
	return (parts.size() == 2)
		? MessageId{ ChatFromText(parts[0]), parts[1].toInt() }
		: MessageId();
}

[[nodiscard]] TimeId VersionDate(not_null<HistoryItem*> item) {
	const auto edited = item->Get<HistoryMessageEdited>();
	return (edited && edited->date > 0) ? edited->date : item->date();
}

[[nodiscard]] TimeId VersionDate(const AyuMessageBase &row) {
	const auto unknown = (row.editDate <= 0)
		|| (std::abs(row.editDate - row.entityCreateDate) <= 1);
	return unknown ? row.date : row.editDate;
}

[[nodiscard]] QJsonObject MakeVersion(
		TimeId date,
		const TextWithEntities &text) {
	auto result = QJsonObject{
		{ u"date"_q, int(date) },
		{ u"text"_q, text.text },
	};
	if (const auto list = EntitiesToJson(text.entities); !list.isEmpty()) {
		result.insert(u"ent"_q, list);
	}
	return result;
}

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
		? u"audio"_q
		: document->isVideoFile()
		? u"video"_q
		: u"file"_q;
}

void InsertThumbnail(QJsonObject &object, const QByteArray &bytes) {
	if (!bytes.isEmpty()) {
		object.insert(u"thumb"_q, QString::fromLatin1(bytes.toBase64()));
	}
}

[[nodiscard]] QJsonObject MakeMedia(not_null<HistoryItem*> item) {
	const auto media = item->media();
	if (!media) {
		return {};
	} else if (const auto photo = media->photo()) {
		const auto size = photo->size(Data::PhotoSize::Large);
		auto result = QJsonObject{
			{ u"kind"_q, u"photo"_q },
			{ u"size"_q, qint64(photo->imageByteSize(
				Data::PhotoSize::Large)) },
			{ u"mime"_q, u"image/jpeg"_q },
		};
		if (size) {
			result.insert(u"w"_q, size->width());
			result.insert(u"h"_q, size->height());
		}
		InsertThumbnail(result, photo->inlineThumbnailBytes());
		return result;
	}
	const auto document = media->document();
	if (!document) {
		return {};
	}
	auto result = QJsonObject{
		{ u"kind"_q, DocumentKind(document) },
		{ u"size"_q, qint64(document->size) },
		{ u"mime"_q, document->mimeString() },
	};
	const auto insert = [&](const QString &key, const QString &value) {
		if (!value.isEmpty()) {
			result.insert(key, value);
		}
	};
	insert(u"name"_q, document->filename());
	if (!document->dimensions.isEmpty()) {
		result.insert(u"w"_q, document->dimensions.width());
		result.insert(u"h"_q, document->dimensions.height());
	}
	if (const auto duration = document->duration(); duration > 0) {
		result.insert(u"dur"_q, duration / 1000.);
	}
	if (const auto voice = document->voice()) {
		insert(u"wave"_q, QString::fromLatin1(
			documentWaveformEncode5bit(voice->waveform).toBase64()));
	}
	if (const auto song = document->song()) {
		insert(u"title"_q, song->title);
		insert(u"perf"_q, song->performer);
	}
	if (const auto sticker = document->sticker()) {
		insert(u"alt"_q, sticker->alt);
	}
	if (!document->inlineThumbnailIsPath()) {
		InsertThumbnail(result, document->inlineThumbnailBytes());
	}
	return result;
}

[[nodiscard]] QVector<MTPDocumentAttribute> MakeAttributes(
		const QJsonObject &media) {
	auto result = QVector<MTPDocumentAttribute>();
	const auto kind = media.value(u"kind"_q).toString();
	const auto name = media.value(u"name"_q).toString();
	const auto w = media.value(u"w"_q).toInt();
	const auto h = media.value(u"h"_q).toInt();
	const auto duration = std::max(media.value(u"dur"_q).toDouble(), 0.);
	const auto video = (kind == u"video"_q)
		|| (kind == u"round"_q)
		|| (kind == u"gif"_q);
	if (video) {
		using Flag = MTPDdocumentAttributeVideo::Flag;
		result.push_back(MTP_documentAttributeVideo(
			MTP_flags((kind == u"round"_q)
				? Flag::f_round_message
				: Flag::f_supports_streaming),
			MTP_double(duration),
			MTP_int(std::max(w, 1)),
			MTP_int(std::max(h, 1)),
			MTPint(),
			MTPdouble(),
			MTPstring(),
			MTPVideoMessageDisplayMetadata()));
		if (kind == u"gif"_q) {
			result.push_back(MTP_documentAttributeAnimated());
		}
	} else if (kind == u"voice"_q || kind == u"audio"_q) {
		using Flag = MTPDdocumentAttributeAudio::Flag;
		const auto voice = (kind == u"voice"_q);
		const auto wave = QByteArray::fromBase64(
			media.value(u"wave"_q).toString().toLatin1());
		result.push_back(MTP_documentAttributeAudio(
			MTP_flags((voice ? Flag::f_voice : Flag())
				| (wave.isEmpty() ? Flag() : Flag::f_waveform)
				| Flag::f_title
				| Flag::f_performer),
			MTP_int(int(duration)),
			MTP_string(media.value(u"title"_q).toString()),
			MTP_string(media.value(u"perf"_q).toString()),
			MTP_bytes(wave)));
	} else if (kind == u"sticker"_q) {
		result.push_back(MTP_documentAttributeSticker(
			MTP_flags(0),
			MTP_string(media.value(u"alt"_q).toString()),
			MTP_inputStickerSetEmpty(),
			MTPMaskCoords()));
	}
	if (!video && w > 0 && h > 0) {
		result.push_back(MTP_documentAttributeImageSize(
			MTP_int(w),
			MTP_int(h)));
	}
	if (!name.isEmpty()) {
		result.push_back(MTP_documentAttributeFilename(MTP_string(name)));
	}
	return result;
}

[[nodiscard]] std::vector<char> SerializeMedia(
		not_null<Main::Session*> session,
		const QJsonObject &media,
		ID dialogId,
		int messageId,
		TimeId date) {
	const auto id = DocumentId(0x7200000000000000ULL
		^ (uint64(dialogId) << 20)
		^ uint64(messageId));
	const auto document = session->data().document(
		id,
		0,
		QByteArray(),
		date,
		MakeAttributes(media),
		media.value(u"mime"_q).toString(),
		InlineImageLocation(),
		ImageWithLocation(),
		ImageWithLocation(),
		false,
		0,
		media.value(u"size"_q).toInteger());
	auto bytes = QByteArray();
	{
		auto stream = QDataStream(&bytes, QIODevice::WriteOnly);
		stream.setVersion(QDataStream::Qt_5_1);
		Serialize::Document::writeToStream(stream, document);
	}
	return std::vector<char>(bytes.begin(), bytes.end());
}

[[nodiscard]] QString MediaFolder(ID userId, ID dialogId) {
	return AyuMessages::mediaRootPath()
		+ QString::number(userId)
		+ '/'
		+ QString::number(dialogId)
		+ '/';
}

[[nodiscard]] QString AbsolutePath(const std::string &stored) {
	const auto path = QString::fromStdString(stored);
	return (path.isEmpty() || path == u"/"_q)
		? QString()
		: QFileInfo(path).isAbsolute()
		? path
		: (AyuMessages::mediaRootPath() + path);
}

[[nodiscard]] QString RelativePath(const QString &path) {
	const auto root = AyuMessages::mediaRootPath();
	return path.startsWith(root) ? path.mid(root.size()) : path;
}

[[nodiscard]] std::optional<AyuMessageBase> FindRow(
		not_null<Main::Session*> session,
		const MessageId &id) {
	if (!id.peer || !id.id) {
		return std::nullopt;
	}
	auto rows = AyuDatabase::getDeletedMessages(
		BareUserId(session),
		DialogId(id.peer),
		0,
		id.id - 1,
		id.id + 1,
		1);
	return rows.empty()
		? std::nullopt
		: std::make_optional(AyuMessageBase(rows.front()));
}

void FillCommon(
		not_null<Main::Session*> session,
		AyuMessageBase &row,
		PeerId peer,
		int id) {
	row = AyuMessageBase();
	row.userId = BareUserId(session);
	row.dialogId = DialogId(peer);
	row.groupedId = 0;
	row.peerId = peer.value & PeerId::kChatTypeMask;
	row.fromId = 0;
	row.topicId = 0;
	row.messageId = id;
	row.date = 0;
	row.flags = 0;
	row.editDate = 0;
	row.views = 0;
	row.fwdFlags = 0;
	row.fwdFromId = 0;
	row.fwdDate = 0;
	row.replyFlags = 0;
	row.replyMessageId = 0;
	row.replyPeerId = 0;
	row.replyTopId = 0;
	row.replyForumTopic = false;
	row.entityCreateDate = base::unixtime::now();
	row.mediaPath = "/";
	row.documentType = 0;
}

void FillText(
		not_null<Main::Session*> session,
		AyuMessageBase &row,
		const QJsonObject &object) {
	const auto text = object.value(u"text"_q).toString();
	const auto entities = EntitiesFromJson(
		session,
		object.value(u"ent"_q).toArray(),
		text.size());
	row.text = text.toStdString();
	row.textEntities = entities.empty()
		? std::vector<char>()
		: AyuMapper::serializeEntities(session, entities);
}

[[nodiscard]] bool SavingAllowed(PeerId peer) {
	const auto &settings = AyuSettings::getInstance();
	return settings.saveDeletedMessages()
		&& !settings.isDeletedSavingExcluded(DialogId(peer));
}

} // namespace

QString ChatText(PeerId id) {
	return peerIsUser(id)
		? ('u' + QString::number(peerToUser(id).bare))
		: peerIsChat(id)
		? ('g' + QString::number(peerToChat(id).bare))
		: peerIsChannel(id)
		? ('c' + QString::number(peerToChannel(id).bare))
		: QString();
}

PeerId ChatFromText(const QString &text) {
	const auto bare = text.mid(1).toULongLong();
	if (!bare) {
		return PeerId();
	}
	switch (text[0].unicode()) {
	case 'u': return peerFromUser(UserId(bare));
	case 'g': return peerFromChat(ChatId(bare));
	case 'c': return peerFromChannel(ChannelId(bare));
	}
	return PeerId();
}

std::optional<Event> MakeDeleted(not_null<HistoryItem*> item) {
	const auto peer = item->history()->peer;
	const auto &text = item->originalText();
	const auto media = MakeMedia(item);
	if (peer->isSelf()
		|| item->isService()
		|| !IsServerMsgId(item->id)
		|| (text.text.isEmpty() && media.isEmpty())) {
		return std::nullopt;
	}
	const auto chat = ChatText(peer->id);
	if (chat.isEmpty()) {
		return std::nullopt;
	}
	auto result = MakeVersion(item->date(), text);
	result.insert(u"t"_q, u"del"_q);
	result.insert(u"chat"_q, chat);
	result.insert(u"id"_q, int(item->id.bare));
	result.insert(u"del"_q, int(base::unixtime::now()));
	result.insert(u"from"_q, ChatText(item->from()->id));
	result.insert(u"name"_q, item->from()->name());
	if (item->out()) {
		result.insert(u"out"_q, true);
	}
	const auto replyTo = item->replyTo().messageId;
	if (replyTo.msg && replyTo.peer == peer->id) {
		result.insert(u"reply"_q, int(replyTo.msg.bare));
	}
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		const auto name = forwarded->originalSender
			? forwarded->originalSender->name()
			: forwarded->originalHiddenSenderInfo
			? forwarded->originalHiddenSenderInfo->name
			: QString();
		if (!name.isEmpty()) {
			result.insert(u"fwd"_q, name);
		}
	}
	if (const auto group = item->groupId()) {
		result.insert(u"group"_q, QString::number(group.raw()));
	}
	if (item->topic()) {
		result.insert(
			u"topic"_q,
			QString::number(item->topicRootId().bare));
	}
	if (!media.isEmpty()) {
		auto object = media;
		const auto row = FindRow(
			&item->history()->session(),
			{ peer->id, int(item->id.bare) });
		object.insert(u"has"_q, row && row->documentType != 0);
		result.insert(u"media"_q, object);
	}
	const auto versions = AyuMessages::getEditedMessages(
		item,
		0,
		0,
		kMaxVersions);
	if (!versions.empty()) {
		auto list = std::vector<QJsonObject>();
		for (const auto &row : versions) {
			list.push_back(MakeVersion(
				VersionDate(row),
				{ QString::fromStdString(row.text) }));
		}
		ranges::sort(list, ranges::less(), [](const QJsonObject &version) {
			return version.value(u"date"_q).toInt();
		});
		auto edits = QJsonArray();
		for (const auto &version : list) {
			edits.push_back(version);
		}
		result.insert(u"edits"_q, edits);
	}
	return result;
}

std::optional<Event> MakeEdited(not_null<HistoryItem*> item) {
	const auto peer = item->history()->peer;
	const auto &text = item->originalText();
	const auto chat = ChatText(peer->id);
	if (peer->isSelf()
		|| item->isService()
		|| !IsServerMsgId(item->id)
		|| chat.isEmpty()
		|| text.text.isEmpty()) {
		return std::nullopt;
	}
	return Event{
		{ u"t"_q, u"edit"_q },
		{ u"chat"_q, chat },
		{ u"id"_q, int(item->id.bare) },
		{ u"edits"_q, QJsonArray{ MakeVersion(VersionDate(item), text) } },
	};
}

bool ApplyDeleted(not_null<Main::Session*> session, const Event &event) {
	const auto peer = ChatFromText(event.value(u"chat"_q).toString());
	const auto id = event.value(u"id"_q).toInt();
	if (!peer
		|| id <= 0
		|| peer == session->userPeerId()
		|| !SavingAllowed(peer)) {
		return false;
	}
	ApplyEdited(session, event);
	if (const auto item = session->data().message(peer, MsgId(id))) {
		if (!item->isDeleted()) {
			if (!SaveDeletedMessage(item)) {
				item->destroy();
			}
		}
		return true;
	} else if (FindRow(session, { peer, id })) {
		return true;
	}
	const auto media = event.value(u"media"_q).toObject();
	auto row = DeletedMessage();
	FillCommon(session, row, peer, id);
	FillText(session, row, event);
	if (row.text.empty() && media.isEmpty()) {
		return false;
	}
	const auto from = ChatFromText(event.value(u"from"_q).toString());
	row.fromId = from
		? ID(from.value & PeerId::kChatTypeMask)
		: event.value(u"out"_q).toBool()
		? row.userId
		: ID(0);
	row.date = event.value(u"date"_q).toInt();
	row.editDate = row.entityCreateDate;
	row.groupedId = event.value(u"group"_q).toString().toLongLong();
	row.topicId = event.value(u"topic"_q).toString().toLongLong();
	if (!media.isEmpty()) {
		const auto photo = (media.value(u"kind"_q).toString() == u"photo"_q);
		row.documentType = photo ? kSavedPhoto : kSavedDocument;
		row.mimeType = media.value(u"mime"_q).toString().toStdString();
		if (!photo) {
			row.documentSerialized = SerializeMedia(
				session,
				media,
				row.dialogId,
				id,
				row.date);
		}
		const auto thumbnail = Images::ExpandInlineBytes(
			QByteArray::fromBase64(
				media.value(u"thumb"_q).toString().toLatin1()));
		if (!thumbnail.isEmpty()) {
			const auto folder = MediaFolder(row.userId, row.dialogId);
			const auto path = folder + QString::number(id) + u"_thumb.jpg"_q;
			auto file = QFile(path);
			if (QDir().mkpath(folder)
				&& file.open(QIODevice::WriteOnly)
				&& file.write(thumbnail) == thumbnail.size()) {
				row.hqThumbPath = RelativePath(path).toStdString();
			}
		}
	}
	AyuDatabase::addDeletedMessage(row);
	return true;
}

void ApplyEdited(not_null<Main::Session*> session, const Event &event) {
	const auto peer = ChatFromText(event.value(u"chat"_q).toString());
	const auto id = event.value(u"id"_q).toInt();
	const auto versions = event.value(u"edits"_q).toArray();
	if (!peer || id <= 0 || versions.isEmpty() || !SavingAllowed(peer)) {
		return;
	}
	const auto known = AyuDatabase::getEditedMessages(
		BareUserId(session),
		DialogId(peer),
		id,
		0,
		0,
		1000);
	for (const auto &value : versions) {
		const auto version = value.toObject();
		auto row = EditedMessage();
		FillCommon(session, row, peer, id);
		FillText(session, row, version);
		row.date = row.editDate = version.value(u"date"_q).toInt();
		const auto exists = ranges::any_of(known, [&](
				const EditedMessage &other) {
			return (VersionDate(other) == row.editDate)
				|| (other.text == row.text);
		});
		if (!exists && !row.text.empty()) {
			AyuDatabase::addEditedMessage(row);
		}
	}
}

StoredMedia FindMedia(
		not_null<Main::Session*> session,
		const QString &key) {
	const auto row = FindRow(session, ParseKey(key));
	if (!row || !row->documentType) {
		return {};
	}
	const auto path = AbsolutePath(row->mediaPath);
	return {
		.path = QFile::exists(path) ? path : QString(),
		.known = true,
	};
}

QString MediaTarget(
		not_null<Main::Session*> session,
		const QString &key) {
	const auto id = ParseKey(key);
	const auto row = FindRow(session, id);
	if (!row || !row->documentType) {
		return QString();
	}
	const auto mime = QString::fromStdString(row->mimeType);
	const auto suffix = (row->documentType == kSavedPhoto)
		? u"jpg"_q
		: (mime == u"application/x-tgsticker"_q)
		? u"tgs"_q
		: (mime == u"audio/ogg"_q)
		? u"ogg"_q
		: QMimeDatabase().mimeTypeForName(mime).preferredSuffix();
	return MediaFolder(row->userId, row->dialogId)
		+ QString::number(id.id)
		+ '.'
		+ (suffix.isEmpty() ? u"bin"_q : suffix);
}

void MediaSaved(
		not_null<Main::Session*> session,
		const QString &key,
		const QString &path) {
	const auto id = ParseKey(key);
	if (const auto row = FindRow(session, id)) {
		AyuDatabase::updateDeletedMessageMedia(
			row->userId,
			row->dialogId,
			row->messageId,
			RelativePath(path).toStdString(),
			row->hqThumbPath);
	}
}

} // namespace AyuSync
