// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/sync/sync_engine.h"

#include "ayu/features/remote/remote_settings.h"
#include "api/api_common.h"
#include "api/api_updates.h"
#include "apiwrap.h"
#include "ayu/features/sync/sync_messages.h"
#include "ayu/utils/telegram_helpers.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "data/data_channel.h"
#include "data/data_document.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/notify/data_notify_settings.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "ui/chat/attach/attach_prepare.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QSysInfo>

namespace AyuSync {
namespace {

constexpr auto kSliceLimit = 100;
constexpr auto kMaxSlicePosts = 3000;
constexpr auto kFetchPeriod = 60.;
constexpr auto kFetchSoon = 1.;
constexpr auto kResolvePeriod = 60.;
constexpr auto kRemovePeriod = 5.;
constexpr auto kTransferTimeout = 30 * 60.;
constexpr auto kDownloadRetry = 60.;
constexpr auto kPartPause = crl::time(1100);
constexpr auto kSaveDelay = crl::time(1000);
constexpr auto kTextGhostDelay = 12;
constexpr auto kMediaGhostDelay = 30;
constexpr auto kMaxFileSize = int64(2'000'000'000);
constexpr auto kMegabyte = int64(1024 * 1024);

[[nodiscard]] QString SystemName() {
#ifdef Q_OS_WIN
	return u"windows"_q;
#elif defined Q_OS_MAC // Q_OS_WIN
	return u"macos"_q;
#else // Q_OS_WIN || Q_OS_MAC
	return u"linux"_q;
#endif // Q_OS_WIN || Q_OS_MAC
}

[[nodiscard]] QString DeviceName() {
#ifdef Q_OS_WIN
	return u"Windows"_q;
#elif defined Q_OS_MAC // Q_OS_WIN
	return u"Mac"_q;
#else // Q_OS_WIN || Q_OS_MAC
	return u"Linux"_q;
#endif // Q_OS_WIN || Q_OS_MAC
}

[[nodiscard]] QString RandomDevice() {
	return QString::fromLatin1(RandomBytes(6).toHex());
}

[[nodiscard]] int FloodWait(const MTP::Error &error) {
	const auto &type = error.type();
	return MTP::IsFloodError(type)
		? std::max(type.mid(type.lastIndexOf('_') + 1).toInt(), 1)
		: 0;
}

base::flat_map<
	not_null<Main::Session*>,
	std::unique_ptr<Engine>> Engines;
base::flat_set<not_null<Main::Account*>> Subscribed;
rpl::lifetime GlobalLifetime;

} // namespace

Engine::Engine(not_null<Main::Session*> session)
: _session(session)
, _userId(qint64(session->userId().bare))
, _api(&session->mtp())
, _tickTimer([=] { tick(); })
, _saveTimer([=] { save(); })
, _partTimer([=] { sendPart(); }) {
	_paused = YoruRemote::Disabled(u"sync"_q);
	load();
	if (_key && _enabled) {
		run();
	}
}

Engine::~Engine() {
	if (_saveTimer.isActive()) {
		save();
	}
}

double Engine::Now() {
	return double(base::unixtime::now());
}

QString Engine::folder() const {
	return cWorkingDir() + u"tdata/ayu_sync/"_q;
}

QString Engine::settingsPath() const {
	return folder()
		+ QString::number(_userId)
		+ u".json"_q;
}

void Engine::load() {
	auto file = QFile(settingsPath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto data = QJsonDocument::fromJson(file.readAll()).object();
	auto key = Key::Parse(data.value(u"key"_q).toString());
	auto state = State::Parse(data.value(u"state"_q).toObject());
	if (!key
		|| !state
		|| key->accountId != _userId) {
		return;
	}
	_key = std::move(key);
	_state = std::move(state);
	_codec = std::make_unique<Codec>(*_key);
	_enabled = data.value(u"enabled"_q).toBool();
	_mediaLimit = data.value(u"media"_q).toInt(kMediaAll);
	_received = data.value(u"received"_q).toInt();
}

void Engine::save() {
	_saveTimer.cancel();
	if (!_key || !_state) {
		QFile::remove(settingsPath());
		return;
	}
	QDir().mkpath(folder());
	auto file = QSaveFile(settingsPath());
	if (!file.open(QIODevice::WriteOnly)) {
		LOG(("Sync Error: could not save the state."));
		return;
	}
	file.write(QJsonDocument(QJsonObject{
		{ u"key"_q, _key->text() },
		{ u"enabled"_q, _enabled },
		{ u"media"_q, _mediaLimit },
		{ u"received"_q, _received },
		{ u"state"_q, _state->serialize() },
	}).toJson(QJsonDocument::Compact));
	file.commit();
}

void Engine::saveDelayed() {
	if (!_saveTimer.isActive()) {
		_saveTimer.callOnce(kSaveDelay);
	}
}

Status Engine::status() const {
	auto result = Status{
		.connected = _key.has_value(),
		.enabled = _enabled,
		.paused = _paused,
		.ready = (_channel != nullptr) && (_checked > 0),
		.problem = _problem,
		.checked = _checked,
		.received = _received,
		.mediaLimit = _mediaLimit,
	};
	if (_state) {
		result.waiting = _state->waitingCount();
		result.dev = _state->dev();
		result.devices = _state->devices();
	}
	return result;
}

rpl::producer<> Engine::changes() const {
	return _changes.events();
}

QString Engine::keyText() const {
	return _key ? _key->text() : QString();
}

ChannelData *Engine::channel() const {
	return _channel;
}

bool Engine::isSyncPeer(not_null<PeerData*> peer) const {
	const auto channel = _key ? peer->asChannel() : nullptr;
	return channel
		&& (int64(peerToChannel(channel->id).bare) == _key->channelId);
}

void Engine::begin(Key key, const QString &dev) {
	halt();
	_key = std::move(key);
	_codec = std::make_unique<Codec>(*_key);
	_state = State(dev.isEmpty() ? RandomDevice() : dev);
	_state->announce(Now());
	_enabled = true;
	_received = 0;
	save();
	run();
}

void Engine::createChannel(Fn<void(bool)> done) {
	using Flag = MTPchannels_CreateChannel::Flag;
	_api.request(MTPchannels_CreateChannel(
		MTP_flags(Flag::f_broadcast),
		MTP_string(u"Yoru Sync"_q),
		MTP_string(tr::ayu_SyncChannelAbout(tr::now)),
		MTPInputGeoPoint(),
		MTPstring(),
		MTPint()
	)).done([=](const MTPUpdates &result) {
		_session->api().applyUpdates(result);
		const auto chats = result.match([](const MTPDupdates &data) {
			return &data.vchats().v;
		}, [](const MTPDupdatesCombined &data) {
			return &data.vchats().v;
		}, [](const auto &) {
			return (const QVector<MTPChat>*)nullptr;
		});
		if (!chats
			|| chats->empty()
			|| chats->front().type() != mtpc_channel) {
			done(false);
			return;
		}
		const auto channel = _session->data().channel(
			chats->front().c_channel().vid());
		prepareChannel(channel);
		done(useChannel(channel));
	}).fail([=](const MTP::Error &error) {
		LOG(("Sync Error: could not create the channel, %1."
			).arg(error.type()));
		done(false);
	}).send();
}

void Engine::prepareChannel(not_null<ChannelData*> channel) {
	const auto history = _session->data().history(channel);
	_session->data().notifySettings().update(
		channel,
		Data::MuteValue{ .forever = true });
	_session->api().toggleHistoryArchived(history, true, [] {});
}

bool Engine::useChannel(not_null<ChannelData*> channel) {
	if (!channel->isBroadcast()
		|| !channel->amCreator()
		|| channel->isPublic()
		|| channel->membersCount() > 1) {
		return false;
	}
	begin({
		.accountId = _userId,
		.channelId = int64(peerToChannel(channel->id).bare),
		.accessHash = int64(channel->accessHash()),
		.secret = RandomBytes(32),
	});
	return true;
}

bool Engine::connect(const QString &keyText) {
	auto key = Key::Parse(keyText);
	if (!key || key->accountId != _userId) {
		return false;
	}
	begin(std::move(*key));
	return true;
}

void Engine::disconnect() {
	if (!_key) {
		return;
	}
	if (_channel && _enabled) {
		const auto ghost = [&] {
			auto options = Api::SendOptions();
			applyGhostScheduling(_session, options, kTextGhostDelay, _channel);
			return options.scheduled;
		}();
		const auto parts = _codec->encode(Packet{
			.dev = _state->dev(),
			.name = DeviceName(),
			.os = SystemName(),
			.time = int(Now()),
			.cur = _state->cursor(),
			.events = { Event{ { u"t"_q, u"bye"_q } } },
		});
		using Flag = MTPmessages_SendMessage::Flag;
		for (const auto &text : parts) {
			_session->api().request(MTPmessages_SendMessage(
				MTP_flags(Flag::f_no_webpage
					| Flag::f_silent
					| (ghost ? Flag::f_schedule_date : Flag())),
				_channel->input(),
				MTPInputReplyTo(),
				MTP_string(text),
				MTP_long(base::RandomValue<uint64>()),
				MTPReplyMarkup(),
				MTPVector<MTPMessageEntity>(),
				MTP_int(ghost),
				MTPint(),
				MTPInputPeer(),
				MTPInputQuickReplyShortcut(),
				MTPlong(),
				MTPlong(),
				MTPSuggestedPost(),
				MTPInputRichMessage()
			)).send();
		}
	}
	halt();
	_key = std::nullopt;
	_codec = nullptr;
	_state = std::nullopt;
	_enabled = false;
	_received = 0;
	save();
	_changes.fire({});
}

void Engine::setEnabled(bool enabled) {
	if (!_key || _enabled == enabled) {
		return;
	}
	_enabled = enabled;
	if (enabled) {
		_state->announce(Now());
		run();
	} else {
		halt();
	}
	save();
	_changes.fire({});
}

void Engine::setPaused(bool paused) {
	if (_paused == paused) {
		return;
	}
	_paused = paused;
	if (_key && _enabled) {
		if (paused) {
			halt();
		} else {
			_state->announce(Now());
			run();
		}
	}
	_changes.fire({});
}

void Engine::setMediaLimit(int megabytes) {
	_mediaLimit = megabytes;
	saveDelayed();
	_changes.fire({});
}

void Engine::checkNow() {
	_nextFetch = _nextResolve = 0.;
	tick();
}

void Engine::run() {
	if (_paused) {
		return;
	}
	_problem = Problem::None;
	_checked = 0;
	_nextFetch = _nextResolve = _nextRemove = _pausedTill = 0.;
	_tickTimer.callEach(crl::time(1000));
	_session->data().newItemAdded(
	) | rpl::on_next([=](not_null<HistoryItem*> item) {
		if (item->history()->peer == _channel) {
			_nextFetch = std::min(_nextFetch, Now() + kFetchSoon);
		}
	}, _runLifetime);
	_changes.fire({});
	crl::on_main(this, [=] { tick(); });
}

void Engine::halt() {
	_tickTimer.cancel();
	_partTimer.cancel();
	_runLifetime.destroy();
	for (const auto id : { &_resolveId, &_fetchId, &_sendId, &_removeId }) {
		_api.request(base::take(*id)).cancel();
	}
	_channel = nullptr;
	_slice.clear();
	_sending = std::nullopt;
	_uploading.clear();
	_downloading.clear();
	_retryAfter.clear();
	QDir(folder() + u"tmp"_q).removeRecursively();
}

void Engine::setProblem(Problem problem) {
	if (_problem != problem) {
		_problem = problem;
		_changes.fire({});
	}
}

void Engine::tick() {
	if (!_enabled || _paused || !_state) {
		return;
	}
	const auto now = Now();
	if (now < _pausedTill) {
		return;
	}
	if (!_channel) {
		if (now >= _nextResolve) {
			resolveChannel();
		}
		return;
	}
	checkDownloads();
	if (now >= _nextFetch) {
		fetch();
	}
	if (!_checked) {
		return;
	}
	sendNext();
	sendMedia();
	if (now >= _nextRemove) {
		_nextRemove = now + kRemovePeriod;
		removePosts();
	}
}

void Engine::resolveChannel() {
	const auto id = ChannelId(_key->channelId);
	const auto ready = [=] {
		const auto channel = _session->data().channelLoaded(id);
		if (!channel || !channel->amIn()) {
			return false;
		}
		_channel = channel;
		setProblem(Problem::None);
		fetch();
		return true;
	};
	if (ready() || _resolveId) {
		return;
	}
	_nextResolve = Now() + kResolvePeriod;
	_resolveId = _api.request(MTPchannels_GetChannels(
		MTP_vector<MTPInputChannel>(1, MTP_inputChannel(
			MTP_long(_key->channelId),
			MTP_long(_key->accessHash)))
	)).done([=](const MTPmessages_Chats &result) {
		_resolveId = 0;
		result.match([&](const auto &data) {
			_session->data().processChats(data.vchats());
		});
		if (!ready()) {
			setProblem(Problem::Channel);
		}
	}).fail([=](const MTP::Error &error) {
		_resolveId = 0;
		LOG(("Sync Error: channel is unavailable, %1.").arg(error.type()));
		setProblem(Problem::Channel);
	}).handleFloodErrors().send();
}

void Engine::fetch() {
	if (_fetchId || !_channel) {
		return;
	}
	_nextFetch = Now() + kFetchPeriod;
	_slice.clear();
	fetchSlice(0);
}

void Engine::fetchSlice(int offsetId) {
	_fetchId = _api.request(MTPmessages_GetHistory(
		_channel->input(),
		MTP_int(offsetId),
		MTP_int(0),
		MTP_int(0),
		MTP_int(kSliceLimit),
		MTP_int(0),
		MTP_int(_state->cursor()),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		_fetchId = 0;
		const auto was = _slice.size();
		parseSlice(result);
		const auto got = int(_slice.size() - was);
		if (got >= kSliceLimit && int(_slice.size()) < kMaxSlicePosts) {
			fetchSlice(_slice.back().id);
		} else {
			process();
		}
	}).fail([=](const MTP::Error &error) {
		_fetchId = 0;
		_slice.clear();
		if (const auto wait = FloodWait(error)) {
			_pausedTill = Now() + wait;
			return;
		}
		LOG(("Sync Error: could not read the channel, %1."
			).arg(error.type()));
		_channel = nullptr;
		_nextResolve = Now() + kResolvePeriod;
		setProblem(Problem::Channel);
	}).handleFloodErrors().send();
}

void Engine::parseSlice(const MTPmessages_Messages &result) {
	result.match([&](const MTPDmessages_messagesNotModified &) {
	}, [&](const auto &data) {
		_session->data().processUsers(data.vusers());
		_session->data().processChats(data.vchats());
		for (const auto &message : data.vmessages().v) {
			auto post = ChannelPost{ .id = int(IdFromMessage(message).bare) };
			message.match([&](const MTPDmessage &data) {
				post.date = data.vdate().v;
				post.text = qs(data.vmessage());
				if (const auto media = data.vmedia()) {
					media->match([&](const MTPDmessageMediaDocument &data) {
						if (const auto document = data.vdocument()) {
							post.document = _session->data().processDocument(
								*document);
						}
					}, [](const auto &) {});
				}
			}, [&](const MTPDmessageService &data) {
				post.date = data.vdate().v;
			}, [](const MTPDmessageEmpty &) {
			});
			_slice.push_back(std::move(post));
		}
	});
}

void Engine::process() {
	auto posts = base::take(_slice);
	ranges::sort(posts, ranges::less(), &ChannelPost::id);
	const auto now = Now();
	_state->expire(now);

	auto needs = std::vector<std::pair<QString, QString>>();
	auto unreadable = false;
	for (const auto &post : posts) {
		const auto retry = _retryAfter.find(post.id);
		if (post.id <= _state->cursor()
			|| _state->processed(post.id)
			|| _downloading.contains(post.id)
			|| (retry != end(_retryAfter) && retry->second > now)) {
			continue;
		}
		const auto decoded = _codec->decode(post.text, post.id);
		switch (decoded.type) {
		case PostType::Packet: {
			const auto &packet = decoded.packet;
			for (const auto &event : _state->receive(
					packet,
					decoded.ids,
					now)) {
				if (apply(event)) {
					++_received;
					const auto key = MessageKey(event);
					const auto media = event.value(u"media"_q).toObject();
					if (media.value(u"has"_q).toBool()
						&& mediaAllowed(media.value(u"size"_q).toInteger())
						&& FindMedia(_session, key).known
						&& !hasFile(key)) {
						needs.emplace_back(key, packet.dev);
					}
				}
			}
			_state->finish(decoded.ids);
		} break;
		case PostType::Media: {
			if (_state->receive(decoded.media, post.id, post.date, now)) {
				const auto wanted = post.document
					&& mediaAllowed(decoded.media.size)
					&& FindMedia(_session, decoded.media.key).known
					&& !hasFile(decoded.media.key);
				if (wanted) {
					startDownload(post, decoded.media);
				} else {
					_state->finish({ post.id });
				}
			} else {
				const auto i = _uploading.find(decoded.media.key);
				if (i != end(_uploading)) {
					QFile::remove(i->second.path);
					_uploading.erase(i);
				}
			}
		} break;
		case PostType::Partial: {
			_state->waiting(post.id, post.date);
		} break;
		case PostType::Unreadable: {
			unreadable = true;
			_state->waiting(post.id, post.date);
		} break;
		case PostType::Foreign: {
			_state->passed(post.id);
		} break;
		}
	}
	for (const auto &[key, dev] : needs) {
		_state->request(key, dev, now);
	}
	_checked = base::unixtime::now();
	_problem = unreadable ? Problem::Unreadable : Problem::None;
	saveDelayed();
	_changes.fire({});
}

bool Engine::apply(const Event &event) {
	const auto type = event.value(u"t"_q).toString();
	if (type == u"del"_q) {
		return ApplyDeleted(_session, event);
	} else if (type == u"edit"_q) {
		ApplyEdited(_session, event);
		return true;
	}
	return false;
}

bool Engine::hasFile(const QString &key) const {
	return !FindMedia(_session, key).path.isEmpty();
}

bool Engine::mediaAllowed(int64 size) const {
	return (_mediaLimit != kMediaNone)
		&& (size <= kMaxFileSize)
		&& (_mediaLimit == kMediaAll || size <= _mediaLimit * kMegabyte);
}

void Engine::startDownload(
		const ChannelPost &post,
		const MediaHeader &header) {
	const auto temp = folder() + u"tmp/"_q;
	QDir().mkpath(temp);
	const auto path = temp + QString::number(post.id) + u".in"_q;
	QFile::remove(path);
	_downloading[post.id] = {
		.header = header,
		.document = post.document,
		.path = path,
		.deadline = Now() + kTransferTimeout,
	};
	post.document->save(
		Data::FileOrigin(Data::FileOriginMessage(
			FullMsgId(_channel->id, MsgId(post.id)))),
		path,
		LoadFromCloudOrLocal,
		true);
}

void Engine::checkDownloads() {
	const auto now = Now();
	auto ready = std::vector<int>();
	auto failed = std::vector<int>();
	for (const auto &[id, download] : _downloading) {
		if (download.path.isEmpty()) {
			continue;
		} else if (download.document->loading()) {
			if (now > download.deadline) {
				failed.push_back(id);
			}
		} else if (QFileInfo(download.path).size()
			== download.document->size) {
			ready.push_back(id);
		} else {
			failed.push_back(id);
		}
	}
	for (const auto id : failed) {
		finishDownload(id, false);
	}
	for (const auto id : ready) {
		auto &download = _downloading[id];
		const auto source = base::take(download.path);
		const auto header = download.header;
		const auto target = MediaTarget(_session, header.key);
		if (target.isEmpty()) {
			QFile::remove(source);
			finishDownload(id, true);
			continue;
		}
		const auto weak = base::make_weak(this);
		crl::async([=, key = *_key] {
			QDir().mkpath(QFileInfo(target).absolutePath());
			const auto temp = target + u".part"_q;
			auto success = DecryptMedia(source, temp, key);
			if (success) {
				QFile::remove(target);
				success = QFile::rename(temp, target);
			} else {
				QFile::remove(temp);
			}
			QFile::remove(source);
			crl::on_main(weak, [=] {
				if (success) {
					MediaSaved(_session, header.key, target);
				}
				finishDownload(id, success);
			});
		});
	}
}

void Engine::finishDownload(int postId, bool success) {
	if (!_downloading.remove(postId) || !_state) {
		return;
	}
	if (success) {
		_retryAfter.remove(postId);
		_state->finish({ postId });
	} else {
		_retryAfter[postId] = Now() + kDownloadRetry;
	}
	saveDelayed();
	_changes.fire({});
}

void Engine::sendNext() {
	if (_sending || _sendId || _partTimer.isActive()) {
		return;
	}
	auto packet = _state->nextPacket(DeviceName(), SystemName(), Now());
	if (!packet) {
		return;
	}
	auto parts = _codec->encode(*packet);
	if (parts.empty()) {
		_state->failed(*packet, Now());
		return;
	}
	_sending = Sending{
		.packet = std::move(*packet),
		.parts = std::move(parts),
	};
	sendPart();
}

void Engine::sendPart() {
	if (!_sending || !_channel) {
		return;
	}
	auto options = Api::SendOptions();
	applyGhostScheduling(_session, options, kTextGhostDelay, _channel);
	using Flag = MTPmessages_SendMessage::Flag;
	_sendId = _api.request(MTPmessages_SendMessage(
		MTP_flags(Flag::f_no_webpage
			| Flag::f_silent
			| (options.scheduled ? Flag::f_schedule_date : Flag())),
		_channel->input(),
		MTPInputReplyTo(),
		MTP_string(_sending->parts[_sending->index]),
		MTP_long(base::RandomValue<uint64>()),
		MTPReplyMarkup(),
		MTPVector<MTPMessageEntity>(),
		MTP_int(options.scheduled),
		MTPint(),
		MTPInputPeer(),
		MTPInputQuickReplyShortcut(),
		MTPlong(),
		MTPlong(),
		MTPSuggestedPost(),
		MTPInputRichMessage()
	)).done([=](const MTPUpdates &result) {
		_sendId = 0;
		_session->api().applyUpdates(result);
		if (++_sending->index < int(_sending->parts.size())) {
			_partTimer.callOnce(kPartPause);
			return;
		}
		_state->sent(_sending->packet, Now());
		_sending = std::nullopt;
		_nextFetch = std::min(_nextFetch, Now() + kFetchSoon);
		saveDelayed();
		_changes.fire({});
	}).fail([=](const MTP::Error &error) {
		_sendId = 0;
		sendFailed(error);
	}).handleFloodErrors().send();
}

void Engine::sendFailed(const MTP::Error &error) {
	LOG(("Sync Error: could not send a packet, %1.").arg(error.type()));
	if (const auto wait = FloodWait(error)) {
		_pausedTill = Now() + wait;
	}
	_state->failed(_sending->packet, Now());
	_sending = std::nullopt;
	saveDelayed();
}

void Engine::sendMedia() {
	const auto now = Now();
	auto expired = std::vector<QString>();
	for (const auto &[key, uploading] : _uploading) {
		if (now > uploading.deadline) {
			expired.push_back(key);
		}
	}
	for (const auto &key : expired) {
		QFile::remove(_uploading[key].path);
		_uploading.remove(key);
		_state->uploadFailed(key, now);
	}
	for (const auto &key : _state->readyUploads(now)) {
		if (_uploading.contains(key)) {
			continue;
		}
		const auto media = FindMedia(_session, key);
		if (!media.known) {
			_state->uploaded(key);
		} else if (media.path.isEmpty()) {
			_state->uploadFailed(key, now);
		} else if (!mediaAllowed(QFileInfo(media.path).size())) {
			_state->uploaded(key);
		} else {
			upload(key, media.path);
			break;
		}
		saveDelayed();
	}
}

void Engine::upload(const QString &key, const QString &source) {
	const auto temp = folder() + u"tmp/"_q;
	QDir().mkpath(temp);
	const auto path = temp + RandomId() + u".yoru"_q;
	const auto size = QFileInfo(source).size();
	_uploading[key] = { .path = path, .deadline = Now() + kTransferTimeout };

	const auto weak = base::make_weak(this);
	crl::async([=, secret = *_key] {
		const auto success = EncryptMedia(source, path, secret);
		crl::on_main(weak, [=] {
			const auto i = _uploading.find(key);
			if (i == end(_uploading) || i->second.path != path || !_channel) {
				QFile::remove(path);
				return;
			}
			auto list = success
				? Storage::PrepareMediaList(
					QStringList{ path },
					st::sendMediaPreviewSize,
					_session->premium())
				: Ui::PreparedList();
			if (!success
				|| list.error != Ui::PreparedList::Error::None
				|| list.files.empty()) {
				QFile::remove(path);
				_uploading.erase(i);
				_state->uploadFailed(key, Now());
				saveDelayed();
				return;
			}
			list.files.front().caption = TextWithTags{
				_codec->encode(MediaHeader{
					.dev = _state->dev(),
					.key = key,
					.size = size,
				}),
			};
			auto options = Api::SendOptions();
			options.silent = true;
			applyGhostScheduling(
				_session,
				options,
				kMediaGhostDelay,
				_channel);
			auto action = Api::SendAction(
				_session->data().history(_channel),
				options);
			action.clearDraft = false;
			_session->api().sendFiles(
				std::move(list),
				SendMediaType::File,
				nullptr,
				action);
		});
	});
}

void Engine::removePosts() {
	if (_removeId) {
		return;
	}
	auto ids = _state->removablePosts(Now());
	if (ids.empty()) {
		return;
	} else if (int(ids.size()) > kSliceLimit) {
		ids.resize(kSliceLimit);
	}
	auto list = QVector<MTPint>();
	for (const auto id : ids) {
		list.push_back(MTP_int(id));
	}
	_removeId = _api.request(MTPchannels_DeleteMessages(
		_channel->inputChannel(),
		MTP_vector<MTPint>(list)
	)).done([=](const MTPmessages_AffectedMessages &result) {
		_removeId = 0;
		_session->api().applyAffectedMessages(_channel, result);
		_session->data().processMessagesDeleted(_channel->id, list);
		_state->removed(ids);
		saveDelayed();
	}).fail([=](const MTP::Error &error) {
		_removeId = 0;
		LOG(("Sync Error: could not delete posts, %1.").arg(error.type()));
		_nextRemove = Now() + std::max(double(FloodWait(error)), 60.);
	}).handleFloodErrors().send();
}

void Engine::noticeDeleted(not_null<HistoryItem*> item) {
	if (!_enabled || _paused || !_state || isSyncPeer(item->history()->peer)) {
		return;
	}
	if (const auto event = deletedEvent(item)) {
		_state->enqueue(*event, Now());
		saveDelayed();
	}
}

void Engine::noticeEdited(not_null<HistoryItem*> item) {
	if (!_enabled || _paused || !_state || isSyncPeer(item->history()->peer)) {
		return;
	}
	if (const auto event = MakeEdited(item)) {
		_state->enqueue(*event, Now());
		saveDelayed();
	}
}

std::optional<Event> Engine::deletedEvent(
		not_null<HistoryItem*> item) const {
	auto result = MakeDeleted(item);
	if (result && result->contains(u"media"_q)) {
		auto media = result->value(u"media"_q).toObject();
		if (!mediaAllowed(media.value(u"size"_q).toInteger())) {
			media.insert(u"has"_q, false);
			result->insert(u"media"_q, media);
		}
	}
	return result;
}

void Start() {
	const auto subscribe = [] {
		for (const auto &[index, account] : Core::App().domain().accounts()) {
			const auto raw = account.get();
			if (!Subscribed.emplace(raw).second) {
				continue;
			}
			raw->lifetime().add([=] { Subscribed.remove(raw); });
			raw->sessionValue(
			) | rpl::filter([](Main::Session *session) {
				return session != nullptr;
			}) | rpl::on_next([](Main::Session *session) {
				session->lifetime().add([=] { Engines.remove(session); });
				Engines.emplace(session, std::make_unique<Engine>(session));
			}, raw->lifetime());
		}
	};
	Core::App().domain().activeSessionValue(
	) | rpl::on_next(subscribe, GlobalLifetime);
	YoruRemote::Changes() | rpl::on_next([] {
		const auto paused = YoruRemote::Disabled(u"sync"_q);
		for (const auto &[session, engine] : Engines) {
			engine->setPaused(paused);
		}
	}, GlobalLifetime);
	Core::App().domain().accountsChanges(
	) | rpl::on_next(subscribe, GlobalLifetime);
}

void Finish() {
	GlobalLifetime.destroy();
}

Engine *Find(not_null<Main::Session*> session) {
	const auto i = Engines.find(session);
	return (i != end(Engines)) ? i->second.get() : nullptr;
}

bool IsSyncPeer(not_null<PeerData*> peer) {
	const auto engine = Find(&peer->session());
	return engine && engine->isSyncPeer(peer);
}

void NoticeDeleted(not_null<HistoryItem*> item) {
	if (const auto engine = Find(&item->history()->session())) {
		engine->noticeDeleted(item);
	}
}

void NoticeEdited(not_null<HistoryItem*> item) {
	if (const auto engine = Find(&item->history()->session())) {
		engine->noticeEdited(item);
	}
}

} // namespace AyuSync
