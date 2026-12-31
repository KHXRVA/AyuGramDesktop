// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/features/sync/sync_protocol.h"

namespace AyuSync {

struct Device {
	QString name;
	QString os;
	int time = 0;
	int cursor = 0;
	int lastPost = 0;
};

class State final {
public:
	explicit State(const QString &dev);

	[[nodiscard]] static std::optional<State> Parse(const QJsonObject &data);
	[[nodiscard]] QJsonObject serialize() const;

	[[nodiscard]] const QString &dev() const;
	[[nodiscard]] const std::map<QString, Device> &devices() const;
	[[nodiscard]] int cursor() const;
	[[nodiscard]] bool hasOutgoing() const;
	[[nodiscard]] int waitingCount() const;
	[[nodiscard]] bool processed(int postId) const;

	void announce(double now);
	void passed(int postId);
	void waiting(int postId, int time);
	void finish(const std::vector<int> &postIds);
	void enqueue(const Event &event, double now);
	void request(const QString &key, const QString &dev, double now);
	[[nodiscard]] std::vector<Event> receive(
		const Packet &packet,
		const std::vector<int> &postIds,
		double now);
	[[nodiscard]] bool receive(
		const MediaHeader &header,
		int postId,
		int time,
		double now);
	[[nodiscard]] std::optional<Packet> nextPacket(
		const QString &name,
		const QString &os,
		double now);
	void sent(const Packet &packet, double now);
	void failed(const Packet &packet, double now);
	[[nodiscard]] std::vector<QString> readyUploads(double now) const;
	void uploaded(const QString &key);
	void uploadFailed(const QString &key, double now);
	[[nodiscard]] std::vector<int> removablePosts(double now) const;
	void removed(const std::vector<int> &postIds);
	void expire(double now);

private:
	struct PostState {
		QString dev;
		int time = 0;
		bool processed = false;
	};
	struct Outgoing {
		Event event;
		double notBefore = 0.;
	};
	struct Upload {
		int post = 0;
		double date = 0.;
		double deadline = 0.;
		bool needed = false;
		int attempts = 0;
	};

	[[nodiscard]] std::map<QString, Device> active(double now) const;
	void add(int postId, const QString &dev, int time, bool processed);
	void markSeen(const QString &key, double now);
	void dropOutgoing(const QString &dedupeKey);

	QString _dev;
	std::map<QString, Device> _devices;
	std::map<int, PostState> _posts;
	int _highest = 0;
	std::vector<Outgoing> _outbox;
	std::map<QString, Upload> _uploads;
	std::map<QString, double> _seen;
	std::map<QString, double> _arrived;
	std::optional<double> _ackSince;

};

} // namespace AyuSync
