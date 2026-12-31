// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/sync/sync_state.h"

#include <QtCore/QJsonDocument>

#include <algorithm>

namespace AyuSync {
namespace {

constexpr auto kDay = 24. * 60 * 60;
constexpr auto kExpiration = 30 * kDay;
constexpr auto kStuckExpiration = 2 * kDay;
constexpr auto kUploadDelay = 20.;
constexpr auto kAckDelay = 5.;
constexpr auto kFirstDelay = 3.;
constexpr auto kOrderDelay = 5.;
constexpr auto kMaxEvents = 40;
constexpr auto kMaxPacketSize = 40 * 1024;
constexpr auto kMaxSeen = 20000;
constexpr auto kMaxAttempts = 6;

[[nodiscard]] QString Type(const Event &event) {
	return event.value(QStringLiteral("t")).toString();
}

[[nodiscard]] bool HasMedia(const Event &event) {
	return event.value(QStringLiteral("media")).toObject().value(
		QStringLiteral("has")).toBool();
}

template <typename Map, typename Predicate>
void EraseIf(Map &map, Predicate &&predicate) {
	for (auto i = begin(map); i != end(map);) {
		if (predicate(*i)) {
			i = map.erase(i);
		} else {
			++i;
		}
	}
}

[[nodiscard]] QJsonObject TimesToJson(const std::map<QString, double> &map) {
	auto result = QJsonObject();
	for (const auto &[key, time] : map) {
		result.insert(key, time);
	}
	return result;
}

[[nodiscard]] std::map<QString, double> TimesFromJson(
		const QJsonValue &value) {
	auto result = std::map<QString, double>();
	const auto object = value.toObject();
	for (auto i = object.begin(); i != object.end(); ++i) {
		result.emplace(i.key(), i.value().toDouble());
	}
	return result;
}

} // namespace

State::State(const QString &dev) : _dev(dev) {
}

std::optional<State> State::Parse(const QJsonObject &data) {
	const auto dev = data.value(QStringLiteral("dev")).toString();
	if (dev.isEmpty()) {
		return std::nullopt;
	}
	auto result = State(dev);
	const auto devices = data.value(QStringLiteral("devices")).toObject();
	for (auto i = devices.begin(); i != devices.end(); ++i) {
		const auto object = i.value().toObject();
		result._devices.emplace(i.key(), Device{
			.name = object.value(QStringLiteral("name")).toString(),
			.os = object.value(QStringLiteral("os")).toString(),
			.time = object.value(QStringLiteral("time")).toInt(),
			.cursor = object.value(QStringLiteral("cursor")).toInt(),
			.lastPost = object.value(QStringLiteral("post")).toInt(),
		});
	}
	for (const auto &value : data.value(QStringLiteral("posts")).toArray()) {
		const auto object = value.toObject();
		result._posts.emplace(
			object.value(QStringLiteral("id")).toInt(),
			PostState{
				.dev = object.value(QStringLiteral("dev")).toString(),
				.time = object.value(QStringLiteral("time")).toInt(),
				.processed = object.value(QStringLiteral("done")).toBool(),
			});
	}
	for (const auto &value : data.value(QStringLiteral("outbox")).toArray()) {
		const auto object = value.toObject();
		result._outbox.push_back({
			.event = object.value(QStringLiteral("event")).toObject(),
			.notBefore = object.value(QStringLiteral("after")).toDouble(),
		});
	}
	const auto uploads = data.value(QStringLiteral("uploads")).toObject();
	for (auto i = uploads.begin(); i != uploads.end(); ++i) {
		const auto object = i.value().toObject();
		result._uploads.emplace(i.key(), Upload{
			.post = object.value(QStringLiteral("post")).toInt(),
			.date = object.value(QStringLiteral("date")).toDouble(),
			.deadline = object.value(QStringLiteral("deadline")).toDouble(),
			.needed = object.value(QStringLiteral("needed")).toBool(),
			.attempts = object.value(QStringLiteral("attempts")).toInt(),
		});
	}
	result._highest = data.value(QStringLiteral("highest")).toInt();
	result._seen = TimesFromJson(data.value(QStringLiteral("seen")));
	result._arrived = TimesFromJson(data.value(QStringLiteral("arrived")));
	const auto ack = data.value(QStringLiteral("ack"));
	if (ack.isDouble()) {
		result._ackSince = ack.toDouble();
	}
	return result;
}

QJsonObject State::serialize() const {
	auto devices = QJsonObject();
	for (const auto &[dev, device] : _devices) {
		devices.insert(dev, QJsonObject{
			{ QStringLiteral("name"), device.name },
			{ QStringLiteral("os"), device.os },
			{ QStringLiteral("time"), device.time },
			{ QStringLiteral("cursor"), device.cursor },
			{ QStringLiteral("post"), device.lastPost },
		});
	}
	auto posts = QJsonArray();
	for (const auto &[id, post] : _posts) {
		posts.push_back(QJsonObject{
			{ QStringLiteral("id"), id },
			{ QStringLiteral("dev"), post.dev },
			{ QStringLiteral("time"), post.time },
			{ QStringLiteral("done"), post.processed },
		});
	}
	auto outbox = QJsonArray();
	for (const auto &item : _outbox) {
		outbox.push_back(QJsonObject{
			{ QStringLiteral("event"), item.event },
			{ QStringLiteral("after"), item.notBefore },
		});
	}
	auto uploads = QJsonObject();
	for (const auto &[key, upload] : _uploads) {
		uploads.insert(key, QJsonObject{
			{ QStringLiteral("post"), upload.post },
			{ QStringLiteral("date"), upload.date },
			{ QStringLiteral("deadline"), upload.deadline },
			{ QStringLiteral("needed"), upload.needed },
			{ QStringLiteral("attempts"), upload.attempts },
		});
	}
	auto result = QJsonObject{
		{ QStringLiteral("dev"), _dev },
		{ QStringLiteral("devices"), devices },
		{ QStringLiteral("posts"), posts },
		{ QStringLiteral("outbox"), outbox },
		{ QStringLiteral("uploads"), uploads },
		{ QStringLiteral("highest"), _highest },
		{ QStringLiteral("seen"), TimesToJson(_seen) },
		{ QStringLiteral("arrived"), TimesToJson(_arrived) },
	};
	if (_ackSince) {
		result.insert(QStringLiteral("ack"), *_ackSince);
	}
	return result;
}

const QString &State::dev() const {
	return _dev;
}

const std::map<QString, Device> &State::devices() const {
	return _devices;
}

int State::cursor() const {
	auto result = _highest;
	for (const auto &[id, post] : _posts) {
		if (!post.processed) {
			result = std::min(result, id - 1);
		}
	}
	return result;
}

bool State::hasOutgoing() const {
	return !_outbox.empty() || !_uploads.empty();
}

int State::waitingCount() const {
	return int(_outbox.size());
}

bool State::processed(int postId) const {
	const auto i = _posts.find(postId);
	return (i != end(_posts)) && i->second.processed;
}

void State::announce(double now) {
	_ackSince = now - kAckDelay;
}

std::map<QString, Device> State::active(double now) const {
	auto result = _devices;
	EraseIf(result, [&](const auto &pair) {
		return (pair.second.time <= now - kExpiration);
	});
	return result;
}

void State::add(int postId, const QString &dev, int time, bool processed) {
	_posts[postId] = { .dev = dev, .time = time, .processed = processed };
	_highest = std::max(_highest, postId);
}

void State::passed(int postId) {
	_highest = std::max(_highest, postId);
}

void State::waiting(int postId, int time) {
	add(postId, QString(), time, false);
}

void State::finish(const std::vector<int> &postIds) {
	for (const auto id : postIds) {
		const auto i = _posts.find(id);
		if (i != end(_posts)) {
			i->second.processed = true;
		}
	}
}

void State::enqueue(const Event &event, double now) {
	auto delay = 0.;
	const auto key = DedupeKey(event);
	if (!key.isEmpty()) {
		if (_seen.contains(key)
			|| std::any_of(begin(_outbox), end(_outbox), [&](
					const Outgoing &item) {
				return DedupeKey(item.event) == key;
			})) {
			return;
		}
		auto order = 0;
		for (const auto &[dev, device] : active(now)) {
			order += (dev < _dev) ? 1 : 0;
		}
		delay = kFirstDelay + kOrderDelay * order;
	} else if (std::any_of(begin(_outbox), end(_outbox), [&](
			const Outgoing &item) {
		return item.event == event;
	})) {
		return;
	}
	_outbox.push_back({ .event = event, .notBefore = now + delay });
}

void State::request(const QString &key, const QString &dev, double now) {
	if (!_arrived.contains(key)) {
		enqueue({
			{ QStringLiteral("t"), QStringLiteral("need") },
			{ QStringLiteral("k"), key },
			{ QStringLiteral("to"), dev },
		}, now);
	}
}

void State::dropOutgoing(const QString &dedupeKey) {
	std::erase_if(_outbox, [&](const Outgoing &item) {
		return DedupeKey(item.event) == dedupeKey;
	});
}

std::vector<Event> State::receive(
		const Packet &packet,
		const std::vector<int> &postIds,
		double now) {
	const auto mine = (packet.dev == _dev);
	const auto lastPost = postIds.empty()
		? 0
		: *std::max_element(begin(postIds), end(postIds));
	for (const auto id : postIds) {
		add(id, packet.dev, packet.time, mine);
	}
	if (mine) {
		for (const auto &event : packet.events) {
			const auto key = MessageKey(event);
			if (Type(event) == QStringLiteral("del")
				&& HasMedia(event)
				&& !key.isEmpty()) {
				const auto i = _uploads.find(key);
				_uploads[key] = Upload{
					.post = lastPost,
					.date = now,
					.deadline = now + kUploadDelay,
					.needed = (i != end(_uploads)) && i->second.needed,
				};
			}
		}
		return {};
	} else if (std::any_of(begin(packet.events), end(packet.events), [](
			const Event &event) {
		return Type(event) == QStringLiteral("bye");
	})) {
		_devices.erase(packet.dev);
		finish(postIds);
		return {};
	}
	const auto known = _devices.find(packet.dev);
	if (known == end(_devices) || known->second.lastPost <= lastPost) {
		_devices[packet.dev] = Device{
			.name = packet.name,
			.os = packet.os,
			.time = packet.time,
			.cursor = packet.cur,
			.lastPost = lastPost,
		};
	}
	auto result = std::vector<Event>();
	for (const auto &event : packet.events) {
		if (Type(event) == QStringLiteral("need")) {
			const auto key = event.value(QStringLiteral("k")).toString();
			if (event.value(QStringLiteral("to")).toString() == _dev
				&& !key.isEmpty()) {
				_uploads.try_emplace(
					key,
					Upload{ .date = now, .deadline = now }
				).first->second.needed = true;
			}
		} else if (const auto key = DedupeKey(event); !key.isEmpty()) {
			dropOutgoing(key);
			if (!_seen.contains(key)) {
				markSeen(key, now);
				result.push_back(event);
			}
		}
	}
	const auto others = active(now);
	EraseIf(_uploads, [&](const auto &pair) {
		const auto &upload = pair.second;
		return !upload.needed
			&& !others.empty()
			&& upload.post
			&& std::none_of(begin(others), end(others), [&](
					const auto &other) {
				return other.second.cursor < upload.post;
			});
	});
	if (!packet.events.empty() && !_ackSince) {
		_ackSince = now;
	}
	return result;
}

bool State::receive(
		const MediaHeader &header,
		int postId,
		int time,
		double now) {
	const auto mine = (header.dev == _dev);
	add(postId, header.dev, time, mine);
	_uploads.erase(header.key);
	_arrived[header.key] = now;
	std::erase_if(_outbox, [&](const Outgoing &item) {
		return Type(item.event) == QStringLiteral("need")
			&& item.event.value(QStringLiteral("k")).toString() == header.key;
	});
	if (!mine && !_ackSince) {
		_ackSince = now;
	}
	return !mine;
}

void State::markSeen(const QString &key, double now) {
	_seen[key] = now;
	if (int(_seen.size()) <= kMaxSeen) {
		return;
	}
	auto times = std::vector<std::pair<double, QString>>();
	for (const auto &[key, time] : _seen) {
		times.emplace_back(time, key);
	}
	std::sort(begin(times), end(times));
	times.resize(kMaxSeen / 4);
	for (const auto &[time, key] : times) {
		_seen.erase(key);
	}
}

std::optional<Packet> State::nextPacket(
		const QString &name,
		const QString &os,
		double now) {
	auto candidates = std::vector<Outgoing>();
	for (const auto &item : _outbox) {
		if (item.notBefore <= now) {
			candidates.push_back(item);
		}
	}
	const auto order = [](const Outgoing &item) {
		return std::pair(!DedupeKey(item.event).isEmpty(), item.notBefore);
	};
	std::stable_sort(begin(candidates), end(candidates), [&](
			const Outgoing &a,
			const Outgoing &b) {
		return order(a) < order(b);
	});
	auto ready = std::vector<Event>();
	auto size = 0;
	for (const auto &item : candidates) {
		size += int(QJsonDocument(item.event).toJson(
			QJsonDocument::Compact).size());
		if (int(ready.size()) == kMaxEvents
			|| (size > kMaxPacketSize && !ready.empty())) {
			break;
		}
		ready.push_back(item.event);
	}
	if (ready.empty() && (!_ackSince || now < *_ackSince + kAckDelay)) {
		return std::nullopt;
	}
	_ackSince = std::nullopt;
	return Packet{
		.dev = _dev,
		.name = name,
		.os = os,
		.time = int(now),
		.cur = cursor(),
		.events = std::move(ready),
	};
}

void State::sent(const Packet &packet, double now) {
	std::erase_if(_outbox, [&](const Outgoing &item) {
		return std::find(
			begin(packet.events),
			end(packet.events),
			item.event) != end(packet.events);
	});
	for (const auto &event : packet.events) {
		if (const auto key = DedupeKey(event); !key.isEmpty()) {
			markSeen(key, now);
		}
	}
}

void State::failed(const Packet &packet, double now) {
	_ackSince = now + 25.;
	for (auto &item : _outbox) {
		if (std::find(
				begin(packet.events),
				end(packet.events),
				item.event) != end(packet.events)) {
			item.notBefore = now + 30.;
		}
	}
}

std::vector<QString> State::readyUploads(double now) const {
	const auto hasOthers = !active(now).empty();
	auto ready = std::vector<std::pair<double, QString>>();
	for (const auto &[key, upload] : _uploads) {
		if ((hasOthers && upload.deadline <= now)
			|| (upload.needed && !upload.attempts)) {
			ready.emplace_back(upload.date, key);
		}
	}
	std::sort(begin(ready), end(ready));
	auto result = std::vector<QString>();
	for (const auto &[date, key] : ready) {
		result.push_back(key);
	}
	return result;
}

void State::uploaded(const QString &key) {
	_uploads.erase(key);
}

void State::uploadFailed(const QString &key, double now) {
	const auto i = _uploads.find(key);
	if (i == end(_uploads)) {
		return;
	}
	auto &upload = i->second;
	upload.deadline = now + 60. * ++upload.attempts;
	if (upload.attempts >= kMaxAttempts) {
		_uploads.erase(i);
	}
}

std::vector<int> State::removablePosts(double now) const {
	const auto others = active(now);
	auto latest = std::map<QString, int>();
	for (const auto &[id, post] : _posts) {
		if (!post.dev.isEmpty()
			&& (post.dev == _dev || others.contains(post.dev))) {
			latest[post.dev] = std::max(latest[post.dev], id);
		}
	}
	const auto till = cursor();
	auto result = std::vector<int>();
	for (const auto &[id, post] : _posts) {
		if (post.dev.isEmpty()) {
			continue;
		}
		const auto i = latest.find(post.dev);
		if (i != end(latest) && i->second == id) {
			continue;
		}
		const auto everyone = !others.empty()
			&& (id <= till)
			&& std::none_of(begin(others), end(others), [&, id = id](
					const auto &other) {
				return (other.first != post.dev)
					&& (other.second.cursor < id);
			});
		if (everyone || post.time < now - kExpiration) {
			result.push_back(id);
		}
	}
	return result;
}

void State::removed(const std::vector<int> &postIds) {
	for (const auto id : postIds) {
		_posts.erase(id);
	}
}

void State::expire(double now) {
	for (auto &[id, post] : _posts) {
		const auto limit = post.dev.isEmpty() ? kStuckExpiration : kExpiration;
		if (!post.processed && post.time < now - limit) {
			post.processed = true;
		}
	}
	EraseIf(_uploads, [&](const auto &pair) {
		return pair.second.date <= now - kExpiration;
	});
	EraseIf(_arrived, [&](const auto &pair) {
		return pair.second <= now - kExpiration;
	});
}

} // namespace AyuSync
