// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <map>
#include <optional>
#include <vector>

namespace AyuSync {

[[nodiscard]] QByteArray RandomBytes(int count);
[[nodiscard]] QString RandomId();

struct Key {
	qint64 accountId = 0;
	qint64 channelId = 0;
	qint64 accessHash = 0;
	QByteArray secret;

	[[nodiscard]] static std::optional<Key> Parse(const QString &text);
	[[nodiscard]] QString text() const;
	[[nodiscard]] QByteArray packetKey() const;
	[[nodiscard]] QByteArray mediaKey(const QByteArray &salt) const;

	friend inline bool operator==(const Key &, const Key &) = default;
};

using Event = QJsonObject;

[[nodiscard]] QString MessageKey(const Event &event);
[[nodiscard]] QString DedupeKey(const Event &event);

struct Packet {
	QString dev;
	QString name;
	QString os;
	int time = 0;
	int cur = 0;
	std::vector<Event> events;

	friend inline bool operator==(const Packet &, const Packet &) = default;
};

struct PacketFile {
	QString name;
	QByteArray data;
};

struct MediaHeader {
	QString dev;
	QString key;
	qint64 size = 0;

	friend inline bool operator==(
		const MediaHeader &,
		const MediaHeader &) = default;
};

enum class PostType {
	Packet,
	Media,
	Partial,
	Unreadable,
	Foreign,
};

struct Post {
	PostType type = PostType::Foreign;
	Packet packet;
	MediaHeader media;
	std::vector<int> ids;
};

class Codec final {
public:
	explicit Codec(Key key);

	[[nodiscard]] static bool IsPacketFile(const QString &name, qint64 size);
	[[nodiscard]] std::optional<PacketFile> encode(
		const Packet &packet) const;
	[[nodiscard]] std::optional<PacketFile> encode(
		const Packet &packet,
		const QString &id,
		const QByteArray &nonce) const;
	[[nodiscard]] QString encode(const MediaHeader &header) const;
	[[nodiscard]] QString encode(
		const MediaHeader &header,
		const QString &id,
		const QByteArray &nonce) const;
	[[nodiscard]] Post decode(const QString &text, int postId);
	[[nodiscard]] Post decodeFile(const QByteArray &file, int postId) const;

private:
	struct Parts {
		std::map<int, QByteArray> values;
		std::vector<int> ids;
	};

	[[nodiscard]] QByteArray associated(
		const QString &prefix,
		const QString &id) const;
	[[nodiscard]] std::optional<QJsonObject> open(
		const QByteArray &data,
		const QString &prefix,
		const QString &id) const;

	[[nodiscard]] Post openPacket(
		const QByteArray &data,
		const QString &id,
		std::vector<int> ids) const;

	const Key _key;
	const QByteArray _packetKey;
	std::map<QString, Parts> _parts;

};

[[nodiscard]] bool EncryptMedia(
	const QString &source,
	const QString &target,
	const Key &key,
	QByteArray salt = QByteArray());
[[nodiscard]] bool DecryptMedia(
	const QString &source,
	const QString &target,
	const Key &key);

} // namespace AyuSync
