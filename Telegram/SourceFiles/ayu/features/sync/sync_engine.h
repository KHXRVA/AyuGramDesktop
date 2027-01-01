// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/features/sync/sync_state.h"
#include "base/timer.h"
#include "base/weak_ptr.h"
#include "mtproto/sender.h"

class ChannelData;
class DocumentData;
class HistoryItem;
class PeerData;

namespace Main {
class Session;
} // namespace Main

namespace AyuSync {

inline constexpr auto kMediaNone = 0;
inline constexpr auto kMediaAll = -1;

enum class Problem {
	None,
	Channel,
	Unreadable,
};

struct Status {
	bool connected = false;
	bool enabled = false;
	bool paused = false;
	bool ready = false;
	Problem problem = Problem::None;
	TimeId checked = 0;
	int received = 0;
	int waiting = 0;
	int mediaLimit = kMediaAll;
	QString dev;
	std::map<QString, Device> devices;
};

class Engine final : public base::has_weak_ptr {
public:
	explicit Engine(not_null<Main::Session*> session);
	~Engine();

	[[nodiscard]] Status status() const;
	[[nodiscard]] rpl::producer<> changes() const;
	[[nodiscard]] QString keyText() const;
	[[nodiscard]] ChannelData *channel() const;
	[[nodiscard]] bool isSyncPeer(not_null<PeerData*> peer) const;

	void createChannel(Fn<void(bool)> done);
	[[nodiscard]] bool useChannel(not_null<ChannelData*> channel);
	[[nodiscard]] bool connect(const QString &keyText);
	void disconnect();
	void setEnabled(bool enabled);
	void setPaused(bool paused);
	void setMediaLimit(int megabytes);
	void refreshChannelRow();
	void checkNow();

	void noticeDeleted(not_null<HistoryItem*> item);
	void noticeEdited(not_null<HistoryItem*> item);

private:
	struct IncomingFile;
	struct ChannelPost {
		int id = 0;
		TimeId date = 0;
		QString text;
		DocumentData *document = nullptr;
		std::shared_ptr<IncomingFile> file;
	};
	struct Sending {
		Packet packet;
		PacketFile file;
		uint64 fileId = 0;
		int part = 0;
	};
	struct Uploading {
		QString path;
		double deadline = 0.;
	};
	struct Downloading {
		MediaHeader header;
		DocumentData *document = nullptr;
		QString path;
		double deadline = 0.;
	};

	[[nodiscard]] static double Now();
	[[nodiscard]] static std::shared_ptr<IncomingFile> PacketFileFrom(
		const MTPDocument &document);
	[[nodiscard]] QString folder() const;
	[[nodiscard]] QString settingsPath() const;
	void load();
	void save();
	void saveDelayed();

	void begin(Key key, const QString &dev = QString());
	void run();
	void halt();
	void resolveChannel();
	void prepareChannel(not_null<ChannelData*> channel);
	void setProblem(Problem problem);
	void tick();

	void fetch();
	void fetchSlice(int offsetId);
	void parseSlice(const MTPmessages_Messages &result);
	void loadPackets();
	void loadPacketPart(int index);
	void stopPackets();
	void process();
	[[nodiscard]] bool skipPost(const ChannelPost &post, double now) const;
	void startDownload(const ChannelPost &post, const MediaHeader &header);
	void checkDownloads();
	void finishDownload(int postId, bool success);

	void sendNext();
	void sendPart();
	void sendPacket();
	void sendFailed(const MTP::Error &error);
	void sendMedia();
	void upload(const QString &key, const QString &source);
	void removePosts();

	[[nodiscard]] bool mediaAllowed(int64 size) const;
	[[nodiscard]] std::optional<Event> deletedEvent(
		not_null<HistoryItem*> item) const;
	[[nodiscard]] bool apply(const Event &event);
	[[nodiscard]] bool hasFile(const QString &key) const;

	const not_null<Main::Session*> _session;
	const qint64 _userId = 0;
	MTP::Sender _api;

	std::optional<Key> _key;
	std::unique_ptr<Codec> _codec;
	std::optional<State> _state;
	bool _enabled = false;
	bool _paused = false;
	int _mediaLimit = kMediaAll;
	int _received = 0;

	ChannelData *_channel = nullptr;
	Problem _problem = Problem::None;
	TimeId _checked = 0;
	double _nextFetch = 0.;
	double _nextResolve = 0.;
	double _nextRemove = 0.;
	double _pausedTill = 0.;
	mtpRequestId _resolveId = 0;
	mtpRequestId _fetchId = 0;
	mtpRequestId _sendId = 0;
	mtpRequestId _removeId = 0;
	std::vector<ChannelPost> _slice;
	base::flat_map<int, mtpRequestId> _packetLoads;
	double _packetsDeadline = 0.;
	std::optional<Sending> _sending;
	base::flat_map<QString, Uploading> _uploading;
	base::flat_map<int, Downloading> _downloading;
	base::flat_map<int, double> _retryAfter;

	base::Timer _tickTimer;
	base::Timer _saveTimer;
	rpl::event_stream<> _changes;
	rpl::lifetime _runLifetime;

};

void Start();
void Finish();
[[nodiscard]] Engine *Find(not_null<Main::Session*> session);
[[nodiscard]] bool IsSyncPeer(not_null<PeerData*> peer);
void NoticeDeleted(not_null<HistoryItem*> item);
void NoticeEdited(not_null<HistoryItem*> item);

} // namespace AyuSync
