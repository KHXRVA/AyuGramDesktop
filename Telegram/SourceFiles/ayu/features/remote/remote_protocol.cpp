// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/remote/remote_protocol.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QtEndian>

#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/objects.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>

namespace YoruRemote {
namespace {

constexpr auto kMaxParts = 50;
constexpr auto kNonceSize = 12;
constexpr auto kTagSize = 16;
constexpr auto kMaxNumber = 9007199254740992.;

const auto kMagic = QByteArrayLiteral("YR1");
const auto kSealSource = QByteArrayLiteral("yoru remote settings 1");
const auto kCertificatePrefix = QByteArrayLiteral("yoru cert 1\n");
const auto kBodyPrefix = QByteArrayLiteral("yoru body 1\n");

struct CipherDeleter {
	void operator()(EVP_CIPHER_CTX *value) const {
		EVP_CIPHER_CTX_free(value);
	}
};
struct DigestDeleter {
	void operator()(EVP_MD_CTX *value) const {
		EVP_MD_CTX_free(value);
	}
};
struct KeyDeleter {
	void operator()(EVP_PKEY *value) const {
		EVP_PKEY_free(value);
	}
};

[[nodiscard]] const uchar *Bytes(const QByteArray &data) {
	return reinterpret_cast<const uchar*>(data.constData());
}

[[nodiscard]] uchar *Bytes(QByteArray &data) {
	return reinterpret_cast<uchar*>(data.data());
}

[[nodiscard]] std::optional<QByteArray> FromBase64(const QByteArray &text) {
	const auto result = QByteArray::fromBase64Encoding(
		text,
		QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
	return result
		? std::make_optional(result.decoded)
		: std::nullopt;
}

[[nodiscard]] std::optional<QByteArray> Unseal(const QByteArray &data) {
	if (data.size() < kNonceSize + kTagSize) {
		return std::nullopt;
	}
	const auto key = QCryptographicHash::hash(
		kSealSource,
		QCryptographicHash::Sha256);
	const auto length = int(data.size()) - kNonceSize - kTagSize;
	auto tag = data.right(kTagSize);
	auto result = QByteArray(length + kTagSize, Qt::Uninitialized);
	auto size = 0;
	auto tail = 0;
	const auto context = std::unique_ptr<EVP_CIPHER_CTX, CipherDeleter>(
		EVP_CIPHER_CTX_new());
	const auto raw = context.get();
	if (!raw
		|| !EVP_DecryptInit_ex(
			raw,
			EVP_aes_256_gcm(),
			nullptr,
			Bytes(key),
			Bytes(data))
		|| (length > 0
			&& !EVP_DecryptUpdate(
				raw,
				Bytes(result),
				&size,
				Bytes(data) + kNonceSize,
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

[[nodiscard]] bool Verify(
		const QByteArray &key,
		const QByteArray &data,
		const QByteArray &signature) {
	const auto der = FromBase64(key);
	if (!der || der->isEmpty() || signature.isEmpty()) {
		return false;
	}
	auto from = Bytes(*der);
	const auto parsed = std::unique_ptr<EVP_PKEY, KeyDeleter>(
		d2i_PUBKEY(nullptr, &from, long(der->size())));
	auto group = std::array<char, 64>();
	auto length = size_t(0);
	if (!parsed
		|| from != Bytes(*der) + der->size()
		|| EVP_PKEY_base_id(parsed.get()) != EVP_PKEY_EC
		|| !EVP_PKEY_get_group_name(
			parsed.get(),
			group.data(),
			group.size(),
			&length)
		|| OBJ_txt2nid(group.data()) != NID_X9_62_prime256v1) {
		return false;
	}
	const auto context = std::unique_ptr<EVP_MD_CTX, DigestDeleter>(
		EVP_MD_CTX_new());
	return context
		&& EVP_DigestVerifyInit(
			context.get(),
			nullptr,
			EVP_sha256(),
			nullptr,
			parsed.get()) == 1
		&& EVP_DigestVerify(
			context.get(),
			Bytes(signature),
			size_t(signature.size()),
			Bytes(data),
			size_t(data.size())) == 1;
}

[[nodiscard]] std::optional<QByteArray> Join(
		const std::vector<QString> &texts) {
	auto total = 0;
	auto parts = std::map<int, QByteArray>();
	for (const auto &text : texts) {
		const auto colon = text.indexOf(u':');
		const auto slash = text.indexOf(u'/');
		if (slash <= 0 || colon <= slash) {
			return std::nullopt;
		}
		auto okIndex = false;
		auto okCount = false;
		const auto index = QStringView(text).left(slash).toInt(&okIndex);
		const auto count = QStringView(text).mid(
			slash + 1,
			colon - slash - 1).toInt(&okCount);
		if (!okIndex
			|| !okCount
			|| count < 1
			|| count > kMaxParts
			|| index < 1
			|| index > count
			|| (total && total != count)) {
			return std::nullopt;
		}
		total = count;
		parts[index] = QStringView(text).mid(colon + 1).toLatin1();
	}
	if (!total || int(parts.size()) != total) {
		return std::nullopt;
	}
	auto result = QByteArray();
	for (const auto &[index, part] : parts) {
		result.append(part);
	}
	return result;
}

[[nodiscard]] qint64 Number(const QJsonValue &value) {
	const auto number = value.toDouble();
	return (number > -kMaxNumber && number < kMaxNumber)
		? qint64(number)
		: 0;
}

[[nodiscard]] std::vector<QString> Strings(const QJsonValue &value) {
	auto result = std::vector<QString>();
	if (value.isString()) {
		result.push_back(value.toString());
	}
	for (const auto &item : value.toArray()) {
		if (const auto text = item.toString(); !text.isEmpty()) {
			result.push_back(text);
		}
	}
	return result;
}

[[nodiscard]] Audience ParseAudience(const QJsonObject &object) {
	const auto i = object.constFind(QStringLiteral("only"));
	if (i == object.constEnd()) {
		return {};
	}
	auto result = Audience{ .limited = true };
	for (const auto &item : i->toArray()) {
		if (const auto id = Number(item); id > 0) {
			result.ids.push_back(id);
		}
	}
	return result;
}

[[nodiscard]] Text ParseText(const QJsonObject &object) {
	return {
		.ru = object.value(QStringLiteral("ru")).toString(),
		.en = object.value(QStringLiteral("en")).toString(),
	};
}

[[nodiscard]] Text ParseText(const QJsonObject &object, const QString &key) {
	const auto ru = object.value(QStringLiteral("ru")).toObject();
	const auto en = object.value(QStringLiteral("en")).toObject();
	return {
		.ru = ru.value(key).toString(),
		.en = en.value(key).toString(),
	};
}

[[nodiscard]] bool Matches(
		const std::vector<QString> &systems,
		const Audience &audience,
		const Place &place) {
	if (std::find(begin(systems), end(systems), place.system)
		== end(systems)) {
		return false;
	}
	return !audience.limited
		|| std::any_of(
			begin(audience.ids),
			end(audience.ids),
			[&](qint64 id) {
				return std::find(
					begin(place.accounts),
					end(place.accounts),
					id) != end(place.accounts);
			});
}

[[nodiscard]] bool GoodHash(const QString &hash) {
	return (hash.size() == 64)
		&& std::all_of(hash.begin(), hash.end(), [](QChar ch) {
			return (ch >= u'0' && ch <= u'9') || (ch >= u'a' && ch <= u'f');
		});
}

} // namespace

QByteArray ReleaseKey() {
	return QByteArrayLiteral("MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE"
		"x0N5DKPtaJ1RfsdbIW/ixRbmdagw9WntkpaywkoVks49FO6UIm65aPJumYrXetgH"
		"dRdWXHxiN+E/dj1aAXGLfg==");
}

std::optional<Answer> Open(
		const std::vector<QString> &texts,
		const QByteArray &root,
		qint64 now,
		qint64 minCertificate) {
	const auto joined = Join(texts);
	const auto sealed = joined ? FromBase64(*joined) : std::nullopt;
	const auto plain = sealed ? Unseal(*sealed) : std::nullopt;
	if (!plain || !plain->startsWith(kMagic)) {
		return std::nullopt;
	}
	auto offset = qsizetype(kMagic.size());
	auto fields = std::array<QByteArray, 3>();
	for (auto &field : fields) {
		if (plain->size() - offset < 2) {
			return std::nullopt;
		}
		const auto size = qsizetype(
			qFromBigEndian<quint16>(plain->constData() + offset));
		offset += 2;
		if (plain->size() - offset < size) {
			return std::nullopt;
		}
		field = plain->mid(offset, size);
		offset += size;
	}
	const auto &[certificate, certificateSign, bodySign] = fields;
	if (!Verify(root, kCertificatePrefix + certificate, certificateSign)) {
		return std::nullopt;
	}
	const auto info = QJsonDocument::fromJson(certificate).object();
	const auto number = Number(info.value(QStringLiteral("n")));
	const auto until = Number(info.value(QStringLiteral("u")));
	const auto key = info.value(QStringLiteral("k")).toString().toLatin1();
	auto body = plain->mid(offset);
	if (until <= now
		|| number < minCertificate
		|| !Verify(key, kBodyPrefix + body, bodySign)) {
		return std::nullopt;
	}
	return Answer{ .body = std::move(body), .certificate = number };
}

std::optional<Settings> Parse(const QByteArray &body) {
	const auto document = QJsonDocument::fromJson(body);
	if (!document.isObject()) {
		return std::nullopt;
	}
	const auto object = document.object();
	auto result = Settings();
	result.time = Number(object.value(QStringLiteral("t")));
	result.bots = Strings(object.value(QStringLiteral("bots")));
	result.support = object.value(QStringLiteral("support")).toString();

	const auto people = object.value(QStringLiteral("people")).toObject();
	for (const auto &item : object.value(QStringLiteral("badges")).toArray()) {
		const auto badge = item.toObject();
		const auto id = badge.value(QStringLiteral("id")).toString();
		if (id.isEmpty()) {
			continue;
		}
		const auto index = int(result.badges.size());
		result.badges.push_back({
			.id = id,
			.icon = badge.value(QStringLiteral("icon")).toString(),
			.color = badge.value(
				QStringLiteral("color")).toString().toUInt(nullptr, 16)
				& 0xFFFFFFU,
			.text = ParseText(badge),
		});
		for (const auto &person : people.value(id).toArray()) {
			if (const auto personId = Number(person)) {
				result.people.emplace(personId, index);
			}
		}
	}
	for (const auto &item : object.value(QStringLiteral("news")).toArray()) {
		const auto news = item.toObject();
		result.news.push_back({
			.id = news.value(QStringLiteral("id")).toVariant().toString(),
			.systems = Strings(news.value(QStringLiteral("os"))),
			.from = Number(news.value(QStringLiteral("from"))),
			.until = Number(news.value(QStringLiteral("until"))),
			.url = news.value(QStringLiteral("url")).toString(),
			.audience = ParseAudience(news),
			.title = ParseText(news, QStringLiteral("title")),
			.text = ParseText(news, QStringLiteral("text")),
		});
	}
	for (const auto &item : object.value(QStringLiteral("off")).toArray()) {
		const auto off = item.toObject();
		result.switches.push_back({
			.feature = off.value(QStringLiteral("f")).toString(),
			.systems = Strings(off.value(QStringLiteral("os"))),
			.min = Number(off.value(QStringLiteral("min"))),
			.max = Number(off.value(QStringLiteral("max"))),
			.until = Number(off.value(QStringLiteral("until"))),
			.audience = ParseAudience(off),
			.text = ParseText(off),
		});
	}
	const auto plugins = object.value(QStringLiteral("plugins")).toObject();
	for (const auto &item : plugins.value(QStringLiteral("ok")).toArray()) {
		if (const auto hash = item.toString(); GoodHash(hash)) {
			result.verifiedPlugins.emplace(hash);
		}
	}
	for (const auto &item : plugins.value(QStringLiteral("bad")).toArray()) {
		const auto blocked = item.toObject();
		const auto hash = blocked.value(QStringLiteral("h")).toString();
		if (GoodHash(hash)) {
			result.blockedPlugins.emplace(hash, ParseText(blocked));
		}
	}
	return result;
}

QString NewsKey(const News &news) {
	return news.id + u':' + QString::number(news.from);
}

const News *FindNews(
		const Settings &settings,
		const Place &place,
		const std::vector<QString> &hidden) {
	for (const auto &news : settings.news) {
		if (news.from <= place.now
			&& place.now < news.until
			&& Matches(news.systems, news.audience, place)
			&& std::find(begin(hidden), end(hidden), NewsKey(news))
				== end(hidden)) {
			return &news;
		}
	}
	return nullptr;
}

const Switch *FindSwitch(
		const Settings &settings,
		const Place &place,
		const QString &feature) {
	for (const auto &off : settings.switches) {
		if (off.feature == feature
			&& place.now < off.until
			&& place.build >= off.min
			&& (!off.max || place.build <= off.max)
			&& Matches(off.systems, off.audience, place)) {
			return &off;
		}
	}
	return nullptr;
}

} // namespace YoruRemote
