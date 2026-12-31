// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "base/basic_types.h"
#include "data/data_msg_id.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

class History;
class HistoryItem;
class PeerData;

namespace Api {
struct MessageToSend;
} // namespace Api

namespace Main {
class Session;
} // namespace Main

namespace MTP {
class Instance;
struct Response;
namespace details {
class SerializedRequest;
} // namespace details
} // namespace MTP

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace AyuPlugins {

enum class MenuPlace {
	Message,
	Chat,
	Drawer,
};

struct Metadata {
	QString id;
	QString name;
	QString description;
	QString author;
	QString version;
};

enum class Trust {
	Unknown,
	Impostor,
	Verified,
	Blocked,
};

struct TrustInfo {
	Trust trust = Trust::Unknown;
	QString reason;
};

struct Info {
	Metadata meta;
	QStringList permissions;
	QStringList granted;
	QString error;
	TrustInfo trust;
	bool approved = false;
	bool enabled = false;
	bool running = false;
	bool hasSettings = false;
};

struct Finding {
	QString level;
	QString code;
	QString detail;
	int line = 0;
};

struct Verdict {
	QString verdict;
	QString desktop;
	bool isolate = false;
	QStringList permissions;
	QStringList reasons;
	QStringList hosts;
	std::vector<Finding> findings;
};

struct MenuItem {
	QString plugin;
	QString key;
	QString text;
	int priority = 0;
	int callback = 0;
};

void Start();
void Finish();

[[nodiscard]] bool Enabled();
void SetEnabled(bool enabled);
[[nodiscard]] bool Accepted();
void Accept();

[[nodiscard]] rpl::producer<> Changes();
[[nodiscard]] rpl::producer<QString> SettingsReloads();
[[nodiscard]] std::vector<Info> List();
[[nodiscard]] std::optional<Info> Find(const QString &id);
[[nodiscard]] QString FilePath(const QString &id);
[[nodiscard]] QStringList Log(const QString &id);

[[nodiscard]] TrustInfo TrustFor(
	const QByteArray &source,
	const QString &name,
	const QString &author);
void Check(
	const QByteArray &source,
	Fn<void(std::optional<Verdict>)> done);
[[nodiscard]] bool Install(
	const Metadata &meta,
	const QByteArray &source,
	const Verdict &verdict);
void Remove(const QString &id, bool withData);
void SetPluginEnabled(const QString &id, bool enabled);
void SetPermission(const QString &id, const QString &name, bool allowed);

void RequestSettings(
	const QString &id,
	int page,
	Fn<void(QJsonArray)> done);
void ChangeSetting(
	const QString &id,
	const QString &key,
	const QJsonValue &value,
	int callback);
void RunCallback(const QString &id, int callback);
void DialogEvent(
	const QString &id,
	int number,
	const QString &event,
	const QJsonValue &value = {});

[[nodiscard]] std::vector<MenuItem> MenuItems(MenuPlace place);
void AddMessageMenu(not_null<Ui::PopupMenu*> menu, HistoryItem *item);
void ClickMenu(
	const MenuItem &item,
	not_null<Main::Session*> session,
	PeerData *peer,
	HistoryItem *message);

[[nodiscard]] bool InterceptSend(
	not_null<Main::Session*> session,
	Api::MessageToSend &message,
	std::optional<MsgId> localMessageId,
	Fn<void(bool)> &finished);
[[nodiscard]] bool InterceptRequest(
	not_null<MTP::Instance*> instance,
	int32 requestId,
	const MTP::details::SerializedRequest &request,
	Fn<void()> proceed);
void ObserveResponse(
	not_null<MTP::Instance*> instance,
	const MTP::Response &response);

} // namespace AyuPlugins
