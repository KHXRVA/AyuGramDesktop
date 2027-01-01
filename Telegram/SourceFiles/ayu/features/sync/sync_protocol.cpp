// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/sync/sync_protocol.h"

#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QRandomGenerator>
#include <QtCore/QStringList>
#include <QtCore/QtEndian>

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <algorithm>

namespace AyuSync {
namespace {

constexpr auto kNonceSize = 12;
constexpr auto kTagSize = 16;
constexpr auto kSecretSize = 32;
constexpr auto kSaltSize = 32;
constexpr auto kPacketIdSize = 12;
constexpr auto kMaxPacketFile = qint64(4 * 1024 * 1024);
constexpr auto kMaxParts = 1000;
constexpr auto kChunkSize = 1024 * 1024;

const auto kKeyPrefix = QStringLiteral("yoru-sync");
const auto kPacketPrefix = QStringLiteral("YORU1");
const auto kMediaPrefix = QStringLiteral("YORU1M");
const auto kPacketSuffix = QStringLiteral(".yorusync");
const auto kPacketMagic = QByteArrayLiteral("YORUPKT1");
const auto kMediaMagic = QByteArrayLiteral("YORUMED1");

constexpr auto kBase64 = QByteArray::Base64UrlEncoding
	| QByteArray::OmitTrailingEquals;

struct ContextDeleter {
	void operator()(EVP_CIPHER_CTX *context) const {
		EVP_CIPHER_CTX_free(context);
	}
};
using Context = std::unique_ptr<EVP_CIPHER_CTX, ContextDeleter>;

[[nodiscard]] const uchar *Bytes(const QByteArray &data) {
	return reinterpret_cast<const uchar*>(data.constData());
}

[[nodiscard]] uchar *Bytes(QByteArray &data) {
	return reinterpret_cast<uchar*>(data.data());
}

[[nodiscard]] std::optional<QByteArray> FromBase64(const QString &text) {
	const auto result = QByteArray::fromBase64Encoding(
		text.toLatin1(),
		QByteArray::Base64UrlEncoding
			| QByteArray::AbortOnBase64DecodingErrors);
	return result
		? std::make_optional(result.decoded)
		: std::nullopt;
}

[[nodiscard]] QString ToBase64(const QByteArray &data) {
	return QString::fromLatin1(data.toBase64(kBase64));
}

[[nodiscard]] QByteArray Hmac(
		const QByteArray &key,
		const QByteArray &data) {
	auto result = QByteArray(32, Qt::Uninitialized);
	auto size = uint(result.size());
	const auto zero = QByteArray(1, 0);
	HMAC(
		EVP_sha256(),
		key.isEmpty() ? zero.constData() : key.constData(),
		int(key.size()),
		Bytes(data),
		size_t(data.size()),
		Bytes(result),
		&size);
	return result;
}

[[nodiscard]] QByteArray Derive(
		const QByteArray &secret,
		const QByteArray &salt,
		const QByteArray &info) {
	const auto pseudo = Hmac(
		salt.isEmpty() ? QByteArray(32, 0) : salt,
		secret);
	return Hmac(pseudo, info + char(1));
}

[[nodiscard]] std::optional<QByteArray> Seal(
		const QByteArray &key,
		const QByteArray &nonce,
		const QByteArray &plain,
		const QByteArray &associated) {
	const auto context = Context(EVP_CIPHER_CTX_new());
	auto result = QByteArray(plain.size() + kTagSize, Qt::Uninitialized);
	auto size = 0;
	auto tail = 0;
	const auto raw = context.get();
	if (!raw
		|| !EVP_EncryptInit_ex(
			raw,
			EVP_aes_256_gcm(),
			nullptr,
			Bytes(key),
			Bytes(nonce))
		|| (!associated.isEmpty()
			&& !EVP_EncryptUpdate(
				raw,
				nullptr,
				&size,
				Bytes(associated),
				int(associated.size())))) {
		return std::nullopt;
	}
	size = 0;
	if ((!plain.isEmpty()
			&& !EVP_EncryptUpdate(
				raw,
				Bytes(result),
				&size,
				Bytes(plain),
				int(plain.size())))
		|| !EVP_EncryptFinal_ex(raw, Bytes(result) + size, &tail)
		|| (size + tail != plain.size())
		|| !EVP_CIPHER_CTX_ctrl(
			raw,
			EVP_CTRL_GCM_GET_TAG,
			kTagSize,
			Bytes(result) + plain.size())) {
		return std::nullopt;
	}
	return result;
}

[[nodiscard]] std::optional<QByteArray> Open(
		const QByteArray &key,
		const QByteArray &nonce,
		const QByteArray &sealed,
		const QByteArray &associated) {
	if (sealed.size() < kTagSize) {
		return std::nullopt;
	}
	const auto length = int(sealed.size()) - kTagSize;
	const auto context = Context(EVP_CIPHER_CTX_new());
	auto tag = sealed.right(kTagSize);
	auto result = QByteArray(length + kTagSize, Qt::Uninitialized);
	auto size = 0;
	auto tail = 0;
	const auto raw = context.get();
	if (!raw
		|| !EVP_DecryptInit_ex(
			raw,
			EVP_aes_256_gcm(),
			nullptr,
			Bytes(key),
			Bytes(nonce))
		|| (!associated.isEmpty()
			&& !EVP_DecryptUpdate(
				raw,
				nullptr,
				&size,
				Bytes(associated),
				int(associated.size())))) {
		return std::nullopt;
	}
	size = 0;
	if ((length > 0
			&& !EVP_DecryptUpdate(
				raw,
				Bytes(result),
				&size,
				Bytes(sealed),
				length))
		|| !EVP_CIPHER_CTX_ctrl(
			raw,
			EVP_CTRL_GCM_SET_TAG,
			kTagSize,
			Bytes(tag))
		|| EVP_DecryptFinal_ex(raw, Bytes(result) + size, &tail) <= 0
		|| (size + tail != length)) {
		return std::nullopt;
	}
	result.resize(length);
	return result;
}

[[nodiscard]] QByteArray ChunkNonce(quint64 index, bool last) {
	auto result = QByteArray(kNonceSize, 0);
	qToBigEndian(index, result.data() + 3);
	result[kNonceSize - 1] = last ? 1 : 0;
	return result;
}

[[nodiscard]] QByteArray ToJson(const QJsonObject &object) {
	return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

} // namespace

QByteArray RandomBytes(int count) {
	auto result = QByteArray(count, Qt::Uninitialized);
	if (RAND_bytes(Bytes(result), count) != 1) {
		QRandomGenerator::system()->generate(result.begin(), result.end());
	}
	return result;
}

QString RandomId() {
	return ToBase64(RandomBytes(9));
}

std::optional<Key> Key::Parse(const QString &text) {
	const auto parts = text.trimmed().split(':');
	if (parts.size() != 6
		|| parts[0] != kKeyPrefix
		|| parts[1] != QStringLiteral("1")) {
		return std::nullopt;
	}
	auto account = false;
	auto channel = false;
	auto access = false;
	auto result = Key{
		.accountId = parts[2].toLongLong(&account),
		.channelId = parts[3].toLongLong(&channel),
		.accessHash = parts[4].toLongLong(&access),
	};
	const auto secret = FromBase64(parts[5]);
	if (!account
		|| !channel
		|| !access
		|| !secret
		|| secret->size() != kSecretSize) {
		return std::nullopt;
	}
	result.secret = *secret;
	return result;
}

QString Key::text() const {
	return QStringList{
		kKeyPrefix,
		QStringLiteral("1"),
		QString::number(accountId),
		QString::number(channelId),
		QString::number(accessHash),
		ToBase64(secret),
	}.join(':');
}

QByteArray Key::packetKey() const {
	return Derive(secret, QByteArray(), "yoru sync packet");
}

QByteArray Key::mediaKey(const QByteArray &salt) const {
	return Derive(secret, salt, "yoru sync media");
}

QString MessageKey(const Event &event) {
	const auto chat = event.value(QStringLiteral("chat")).toString();
	const auto id = event.value(QStringLiteral("id")).toInt();
	return (chat.isEmpty() || !id)
		? QString()
		: (chat + ':' + QString::number(id));
}

QString DedupeKey(const Event &event) {
	const auto key = MessageKey(event);
	const auto type = event.value(QStringLiteral("t")).toString();
	if (key.isEmpty()) {
		return QString();
	} else if (type == QStringLiteral("del")) {
		return QStringLiteral("del:") + key;
	} else if (type == QStringLiteral("edit")) {
		auto dates = QStringList();
		for (const auto &edit : event.value(
				QStringLiteral("edits")).toArray()) {
			dates.push_back(QString::number(
				edit.toObject().value(QStringLiteral("date")).toInt()));
		}
		return QStringLiteral("edit:") + key + ':' + dates.join(',');
	}
	return QString();
}

Codec::Codec(Key key)
: _key(std::move(key))
, _packetKey(_key.packetKey()) {
}

QByteArray Codec::associated(
		const QString &prefix,
		const QString &id) const {
	return (prefix
		+ ':'
		+ id
		+ ':'
		+ QString::number(_key.accountId)).toUtf8();
}

bool Codec::IsPacketFile(const QString &name, qint64 size) {
	return name.endsWith(kPacketSuffix) && (size <= kMaxPacketFile);
}

std::optional<PacketFile> Codec::encode(const Packet &packet) const {
	return encode(packet, RandomId(), RandomBytes(kNonceSize));
}

std::optional<PacketFile> Codec::encode(
		const Packet &packet,
		const QString &id,
		const QByteArray &nonce) const {
	auto events = QJsonArray();
	for (const auto &event : packet.events) {
		events.push_back(event);
	}
	const auto sealed = Seal(_packetKey, nonce, ToJson({
		{ QStringLiteral("v"), 1 },
		{ QStringLiteral("dev"), packet.dev },
		{ QStringLiteral("name"), packet.name },
		{ QStringLiteral("os"), packet.os },
		{ QStringLiteral("time"), packet.time },
		{ QStringLiteral("cur"), packet.cur },
		{ QStringLiteral("ev"), events },
	}), associated(kPacketPrefix, id));
	const auto header = kPacketMagic + id.toLatin1();
	if (!sealed
		|| header.size() != kPacketMagic.size() + kPacketIdSize
		|| (header.size() + nonce.size() + sealed->size() > kMaxPacketFile)) {
		return std::nullopt;
	}
	return PacketFile{
		.name = id + kPacketSuffix,
		.data = header + nonce + *sealed,
	};
}

QString Codec::encode(const MediaHeader &header) const {
	return encode(header, RandomId(), RandomBytes(kNonceSize));
}

QString Codec::encode(
		const MediaHeader &header,
		const QString &id,
		const QByteArray &nonce) const {
	const auto sealed = Seal(_packetKey, nonce, ToJson({
		{ QStringLiteral("v"), 1 },
		{ QStringLiteral("dev"), header.dev },
		{ QStringLiteral("k"), header.key },
		{ QStringLiteral("size"), header.size },
	}), associated(kMediaPrefix, id));
	return sealed
		? QStringList{ kMediaPrefix, id, ToBase64(nonce + *sealed) }.join(':')
		: QString();
}

std::optional<QJsonObject> Codec::open(
		const QByteArray &data,
		const QString &prefix,
		const QString &id) const {
	if (data.size() < kNonceSize + kTagSize) {
		return std::nullopt;
	}
	const auto plain = Open(
		_packetKey,
		data.left(kNonceSize),
		data.mid(kNonceSize),
		associated(prefix, id));
	if (!plain) {
		return std::nullopt;
	}
	const auto document = QJsonDocument::fromJson(*plain);
	const auto object = document.object();
	return (document.isObject()
			&& object.value(QStringLiteral("v")).toInt() == 1)
		? std::make_optional(object)
		: std::nullopt;
}

Post Codec::decode(const QString &text, int postId) {
	const auto unreadable = Post{ .type = PostType::Unreadable };
	const auto fields = text.trimmed().split(':');
	if (fields.size() == 3 && fields[0] == kMediaPrefix) {
		const auto data = FromBase64(fields[2]);
		const auto object = data
			? open(*data, kMediaPrefix, fields[1])
			: std::nullopt;
		if (!object) {
			return unreadable;
		}
		return Post{
			.type = PostType::Media,
			.media = {
				.dev = object->value(QStringLiteral("dev")).toString(),
				.key = object->value(QStringLiteral("k")).toString(),
				.size = object->value(QStringLiteral("size")).toInteger(),
			},
			.ids = { postId },
		};
	} else if (fields.size() != 5 || fields[0] != kPacketPrefix) {
		return Post{ .type = PostType::Foreign };
	}
	const auto index = fields[2].toInt();
	const auto count = fields[3].toInt();
	const auto data = FromBase64(fields[4]);
	if (!data
		|| count < 1
		|| count > kMaxParts
		|| index < 1
		|| index > count) {
		return unreadable;
	}
	const auto &id = fields[1];
	auto &parts = _parts[id];
	parts.values[index] = *data;
	if (std::find(begin(parts.ids), end(parts.ids), postId)
		== end(parts.ids)) {
		parts.ids.push_back(postId);
	}
	if (int(parts.values.size()) < count) {
		return Post{ .type = PostType::Partial };
	}
	const auto ready = std::move(parts);
	_parts.erase(id);
	auto combined = QByteArray();
	for (auto i = 1; i <= count; ++i) {
		const auto j = ready.values.find(i);
		if (j == end(ready.values)) {
			return unreadable;
		}
		combined.append(j->second);
	}
	return openPacket(combined, id, ready.ids);
}

Post Codec::decodeFile(const QByteArray &file, int postId) const {
	const auto headerSize = kPacketMagic.size() + kPacketIdSize;
	if (file.size() <= headerSize || !file.startsWith(kPacketMagic)) {
		return Post{ .type = PostType::Foreign };
	}
	return openPacket(
		file.mid(headerSize),
		QString::fromLatin1(file.mid(kPacketMagic.size(), kPacketIdSize)),
		{ postId });
}

Post Codec::openPacket(
		const QByteArray &data,
		const QString &id,
		std::vector<int> ids) const {
	const auto object = open(data, kPacketPrefix, id);
	if (!object) {
		return Post{ .type = PostType::Unreadable };
	}
	auto result = Post{
		.type = PostType::Packet,
		.packet = {
			.dev = object->value(QStringLiteral("dev")).toString(),
			.name = object->value(QStringLiteral("name")).toString(),
			.os = object->value(QStringLiteral("os")).toString(),
			.time = object->value(QStringLiteral("time")).toInt(),
			.cur = object->value(QStringLiteral("cur")).toInt(),
		},
		.ids = std::move(ids),
	};
	for (const auto &event : object->value(
			QStringLiteral("ev")).toArray()) {
		result.packet.events.push_back(event.toObject());
	}
	std::sort(begin(result.ids), end(result.ids));
	return result;
}

bool EncryptMedia(
		const QString &source,
		const QString &target,
		const Key &key,
		QByteArray salt) {
	auto input = QFile(source);
	auto output = QFile(target);
	if (salt.isEmpty()) {
		salt = RandomBytes(kSaltSize);
	}
	if (!input.open(QIODevice::ReadOnly)
		|| !output.open(QIODevice::WriteOnly)
		|| output.write(kMediaMagic + salt) != kMediaMagic.size() + kSaltSize) {
		return false;
	}
	const auto mediaKey = key.mediaKey(salt);
	auto left = input.size();
	for (auto index = quint64();; ++index) {
		const auto count = std::min(left, qint64(kChunkSize));
		const auto last = (left <= kChunkSize);
		const auto chunk = input.read(count);
		if (chunk.size() != count) {
			return false;
		}
		const auto sealed = Seal(
			mediaKey,
			ChunkNonce(index, last),
			chunk,
			QByteArray());
		if (!sealed || output.write(*sealed) != sealed->size()) {
			return false;
		}
		left -= count;
		if (last) {
			return output.flush();
		}
	}
}

bool DecryptMedia(
		const QString &source,
		const QString &target,
		const Key &key) {
	constexpr auto kSealedChunk = qint64(kChunkSize + kTagSize);
	auto input = QFile(source);
	auto output = QFile(target);
	if (!input.open(QIODevice::ReadOnly)
		|| !output.open(QIODevice::WriteOnly)) {
		return false;
	}
	const auto headerSize = kMediaMagic.size() + kSaltSize;
	const auto header = input.read(headerSize);
	if (header.size() != headerSize || !header.startsWith(kMediaMagic)) {
		return false;
	}
	const auto mediaKey = key.mediaKey(header.right(kSaltSize));
	auto left = input.size() - headerSize;
	for (auto index = quint64();; ++index) {
		const auto count = std::min(left, kSealedChunk);
		const auto last = (left <= kSealedChunk);
		const auto chunk = input.read(count);
		if (chunk.size() != count) {
			return false;
		}
		const auto plain = Open(
			mediaKey,
			ChunkNonce(index, last),
			chunk,
			QByteArray());
		if (!plain || output.write(*plain) != plain->size()) {
			return false;
		}
		left -= count;
		if (last) {
			return output.flush();
		}
	}
}

} // namespace AyuSync
