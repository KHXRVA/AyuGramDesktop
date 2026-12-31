// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QObject>
#include <QtCore/QProcess>

namespace AyuPlugins {

struct HostConfig {
	QString key;
	QString workPath;
	QStringList paths;
	bool network = false;
};

[[nodiscard]] bool SandboxSupported();
void ForgetSandbox(const QString &key);

class Host final : public QObject {
public:
	using Reply = Fn<void(const QJsonValue &result, const QString &error)>;
	using Command = Fn<void(
		const QString &plugin,
		const QString &method,
		const QJsonObject &args)>;
	using Ask = Fn<void(
		const QString &plugin,
		const QString &method,
		const QJsonObject &args,
		Reply reply)>;

	using Died = Fn<void(
		const QString &reason,
		const QStringList &suspects)>;

	Host(
		HostConfig config,
		Command command,
		Ask ask,
		Died died);
	~Host();

	[[nodiscard]] bool start();
	[[nodiscard]] bool allow(const QString &path);
	void stop();
	void wait(crl::time timeout);
	void call(
		const QString &plugin,
		const QString &method,
		const QJsonObject &args,
		Reply reply = nullptr,
		crl::time timeout = 30 * crl::time(1000));

private:
	struct Sandbox;
	struct Waiting {
		QString plugin;
		Reply reply;
	};

	[[nodiscard]] bool prepareSandbox();
	void write(const QJsonObject &object);
	void read();
	void handle(const QByteArray &line);
	void timedOut(int id);
	void finished();

	HostConfig _config;
	Command _command;
	Ask _ask;
	Died _died;
	std::unique_ptr<Sandbox> _sandbox;
	QProcess _process;
	QByteArray _buffer;
	base::flat_map<int, Waiting> _waiting;
	int _lastId = 0;
	base::flat_map<QString, int> _timeouts;
	bool _stopping = false;

};

} // namespace AyuPlugins
