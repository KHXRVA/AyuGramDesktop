// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/plugins/plugins_manager.h"

#include "ayu/features/remote/remote_settings.h"
#include "api/api_common.h"
#include "api/api_editing.h"
#include "api/api_sending.h"
#include "apiwrap.h"
#include "ayu/features/plugins/plugin_convert.h"
#include "ayu/features/plugins/plugin_host.h"
#include "ayu/features/plugins/plugin_runtime.h"
#include "ayu/features/sync/sync_engine.h"
#include "ayu/ui/boxes/plugin_info_box.h"
#include "ayu/ui/plugins/plugins_ui.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "chat_helpers/message_field.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/version.h"
#include "data/data_drafts.h"
#include "data/data_folder.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/data_web_page.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mtproto/details/mtproto_serialized_request.h"
#include "mtproto/mtp_instance.h"
#include "mtproto/mtproto_response.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "styles/style_menu_icons.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/widgets/popup_menu.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace AyuPlugins {
namespace {

constexpr auto kLoadTimeout = crl::time(40 * 1000);
constexpr auto kSendTimeout = crl::time(8 * 1000);
constexpr auto kRequestTimeout = crl::time(1000);
constexpr auto kSettingsTimeout = crl::time(15 * 1000);
constexpr auto kStartingPeriod = crl::time(20 * 1000);
constexpr auto kActingPeriod = crl::time(5 * 1000);
constexpr auto kRestartPeriod = crl::time(10 * 60 * 1000);
constexpr auto kSendPeriod = crl::time(60 * 1000);
constexpr auto kQuitTimeout = crl::time(700);
constexpr auto kCheckerPeriod = crl::time(60 * 1000);
constexpr auto kProcessorCheck = crl::time(15 * 1000);
constexpr auto kProcessorShare = 0.7;
constexpr auto kMaxBusyChecks = 4;
constexpr auto kMaxSends = 30;
constexpr auto kMaxLogLines = 400;
constexpr auto kMaxFileSize = 8 * 1024 * 1024;
constexpr auto kMaxTrackedRequests = 1000;

struct Plugin {
	Metadata meta;
	QByteArray source;
	QString path;
	QString hash;
	QString error;
	QString approvedHash;
	QStringList permissions;
	base::flat_set<QString> granted;
	QJsonObject settings;
	bool enabled = false;
	bool loaded = false;
	bool hasSettings = false;
	bool sendHook = false;
	int sendPriority = 0;
	base::flat_map<QString, base::flat_set<mtpTypeId>> requestHooks;
	base::flat_set<QString> updateHooks;
	std::vector<MenuItem> menu;
	std::vector<MenuPlace> menuPlaces;
	QString group;
	std::vector<crl::time> sends;
	crl::time crashed = 0;
	int suspected = 0;
	bool isolate = false;
	bool split = false;
	crl::time linkShown = 0;
	QStringList log;
};

struct Group {
	std::unique_ptr<Host> host;
	std::vector<QString> plugins;
	int64 processorTime = -1;
	int busy = 0;
};

struct PendingSend {
	base::weak_ptr<Main::Session> session;
	Api::MessageToSend message;
	std::optional<MsgId> localMessageId;
	Fn<void(bool)> finished;
	std::vector<QString> order;
	int index = 0;
};

struct TrackedRequest {
	QPointer<MTP::Instance> instance;
	mtpTypeId type = 0;
};

[[nodiscard]] QString StateFile() {
	return DataPath() + u"state.json"_q;
}

[[nodiscard]] QString MarkerFile() {
	return DataPath() + u"running.json"_q;
}

[[nodiscard]] QJsonObject ReadObject(const QString &path) {
	auto file = QFile(path);
	return file.open(QIODevice::ReadOnly)
		? QJsonDocument::fromJson(file.readAll()).object()
		: QJsonObject();
}

bool WriteObject(const QString &path, const QJsonObject &object) {
	if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
		return false;
	}
	auto file = QSaveFile(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	file.write(QJsonDocument(object).toJson());
	return file.commit();
}

[[nodiscard]] QString HashOf(const QByteArray &source) {
	return QString::fromLatin1(QCryptographicHash::hash(
		source,
		QCryptographicHash::Sha256).toHex());
}

[[nodiscard]] bool ClaimsYoru(const QString &author) {
	static const auto similar = base::flat_map<QChar, QChar>{
		{ QChar(0x0430), 'a' },
		{ QChar(0x0435), 'e' },
		{ QChar(0x043E), 'o' },
		{ QChar(0x0440), 'p' },
		{ QChar(0x0441), 'c' },
		{ QChar(0x0443), 'y' },
		{ QChar(0x0445), 'x' },
		{ QChar(0x0455), 's' },
		{ QChar(0x0456), 'i' },
		{ QChar(0x0501), 'd' },
		{ QChar(0x051D), 'w' },
		{ QChar(0x04BB), 'h' },
		{ QChar(0x0433), 'r' },
	};
	auto plain = QString();
	const auto lower = author.normalized(
		QString::NormalizationForm_KC).toLower();
	for (const auto ch : lower) {
		if (ch == '0') {
			plain.append('o');
		} else if (ch.isLetterOrNumber()) {
			const auto i = similar.find(ch);
			plain.append((i != end(similar)) ? i->second : ch);
		}
	}
	return (plain == u"yoru"_q)
		|| plain.contains(u"yorugram"_q)
		|| plain.contains(u"yoruhelp"_q)
		|| plain.contains(u"shxdw"_q);
}

[[nodiscard]] TrustInfo ComputeTrust(
		const QString &hash,
		const QString &author) {
	switch (YoruRemote::TrustOfPlugin(hash)) {
	case YoruRemote::PluginTrust::Verified:
		return { .trust = Trust::Verified };
	case YoruRemote::PluginTrust::Blocked:
		return {
			.trust = Trust::Blocked,
			.reason = YoruRemote::BlockedPluginText(hash),
		};
	case YoruRemote::PluginTrust::Unknown:
		break;
	}
	return { .trust = ClaimsYoru(author)
		? Trust::Impostor
		: Trust::Unknown };
}

[[nodiscard]] bool IsBlocked(const QString &hash) {
	return YoruRemote::TrustOfPlugin(hash)
		== YoruRemote::PluginTrust::Blocked;
}

[[nodiscard]] bool CrashedAfter(const QDateTime &moment) {
	const auto dumps = QDir(cWorkingDir() + u"tdata/dumps"_q).entryInfoList(
		{ u"*.dmp"_q },
		QDir::Files,
		QDir::Time);
	return !dumps.isEmpty()
		&& moment.isValid()
		&& (dumps.front().lastModified() >= moment);
}

void RemoveMarker() {
	if (QFile::exists(MarkerFile()) && !QFile::remove(MarkerFile())) {
		WriteObject(MarkerFile(), {});
	}
}

[[nodiscard]] QStringList ToStrings(const QJsonValue &value) {
	auto result = QStringList();
	for (const auto &item : value.toArray()) {
		result.push_back(item.toString());
	}
	return result;
}

[[nodiscard]] QString SoloKey(const QString &id) {
	return u"solo:"_q + id;
}

[[nodiscard]] QString GroupKey(const Plugin &plugin) {
	return (plugin.isolate || plugin.split)
		? SoloKey(plugin.meta.id)
		: u"shared:%1%2"_q.arg(
			plugin.granted.contains(u"network"_q) ? u"n"_q : QString(),
			plugin.granted.contains(u"requests"_q) ? u"r"_q : QString());
}

[[nodiscard]] QString PluginDataPath(const QString &id) {
	return DataPath() + id;
}

[[nodiscard]] int AccountIndex(not_null<Main::Session*> session) {
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (account.get() == &session->account()) {
			return index;
		}
	}
	return 0;
}

[[nodiscard]] Main::Session *SessionByIndex(int index) {
	for (const auto &[i, account] : Core::App().domain().accounts()) {
		if (i == index) {
			return account->maybeSession();
		}
	}
	return nullptr;
}

[[nodiscard]] Main::Session *SessionByInstance(
		not_null<MTP::Instance*> instance) {
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		const auto session = account->maybeSession();
		if (session && (&account->mtp() == instance)) {
			return session;
		}
	}
	return nullptr;
}

[[nodiscard]] QJsonArray AccountsJson() {
	auto result = QJsonArray();
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (const auto session = account->maybeSession()) {
			result.push_back(QJsonObject{
				{ u"index"_q, index },
				{ u"user"_q, PeerToJson(session->user()) },
			});
		}
	}
	return result;
}

[[nodiscard]] int ActiveIndex() {
	const auto &domain = Core::App().domain();
	const auto session = domain.started()
		? domain.active().maybeSession()
		: nullptr;
	return session ? AccountIndex(session) : 0;
}

class Manager final : public QObject {
public:
	void start();
	void finish();

	void setEnabled(bool enabled);
	void setPaused(bool paused);
	[[nodiscard]] bool enabled() const {
		return _enabled;
	}
	[[nodiscard]] bool accepted() const {
		return _accepted;
	}
	void accept();

	[[nodiscard]] rpl::producer<> changes() const {
		return _changes.events();
	}
	[[nodiscard]] rpl::producer<QString> settingsReloads() const {
		return _settingsReloads.events();
	}
	[[nodiscard]] std::vector<Info> list();
	[[nodiscard]] std::optional<Info> find(const QString &id) const;
	[[nodiscard]] QStringList log(const QString &id) const;
	[[nodiscard]] QString filePath(const QString &id) const;

	void check(
		const QByteArray &source,
		Fn<void(std::optional<Verdict>)> done);
	[[nodiscard]] bool install(
		const Metadata &meta,
		const QByteArray &source,
		const Verdict &verdict);
	void remove(const QString &id, bool withData);
	void setPluginEnabled(const QString &id, bool enabled);
	void setPermission(const QString &id, const QString &name, bool allowed);

	void call(
		const QString &id,
		const QString &method,
		const QJsonObject &args,
		Host::Reply reply = nullptr,
		crl::time timeout = kSettingsTimeout);
	void changeSetting(
		const QString &id,
		const QString &key,
		const QJsonValue &value,
		int callback);

	[[nodiscard]] std::vector<MenuItem> menuItems(MenuPlace place) const;

	[[nodiscard]] bool interceptSend(
		not_null<Main::Session*> session,
		Api::MessageToSend &message,
		std::optional<MsgId> localMessageId,
		Fn<void(bool)> &finished);
	[[nodiscard]] bool interceptRequest(
		not_null<MTP::Instance*> instance,
		mtpRequestId requestId,
		const MTP::details::SerializedRequest &request,
		Fn<void()> proceed);
	void observeResponse(
		not_null<MTP::Instance*> instance,
		const MTP::Response &response);

private:
	using SendQueue = std::deque<std::shared_ptr<PendingSend>>;

	void readState();
	void saveState();
	void scan();
	void checkCrash();
	void writeMarker();
	void acting(const QString &id);
	void applyBlocks();

	void startAll();
	void stopAll();
	void launch(Plugin &plugin);
	void shutdown(Plugin &plugin);
	[[nodiscard]] Group *ensureGroup(const QString &key);
	void releaseGroup(const QString &key);
	void restartGroup(const QString &key);
	void regroup();
	void resetRuntime(Plugin &plugin);
	void died(
		const QString &key,
		const QString &reason,
		const QStringList &suspects);
	void checkProcessor();
	void processorChecked(const QString &key, int64 time);
	void disable(Plugin &plugin, const QString &error);
	void subscribeToAccounts();
	void subscribeToSession(not_null<Main::Session*> session);
	void newItem(not_null<HistoryItem*> item);

	void command(
		const QString &id,
		const QString &method,
		const QJsonObject &args);
	void ask(
		const QString &id,
		const QString &method,
		const QJsonObject &args,
		Host::Reply reply);
	void addLog(
		Plugin &plugin,
		const QString &text,
		const QString &level = {});
	void send(Plugin &plugin, const QJsonObject &args);
	void edit(const QJsonObject &args);
	void rawRequest(
		Plugin &plugin,
		const QJsonObject &args,
		Host::Reply reply);
	void addMenuItem(Plugin &plugin, const QJsonObject &args);
	void openLink(Plugin &plugin, const QString &url);

	void processQueue(not_null<History*> history);
	void sendNow(std::shared_ptr<PendingSend> pending, bool cancelled);
	void askRequest(
		std::vector<QString> order,
		int index,
		QPointer<MTP::Instance> instance,
		mtpRequestId requestId,
		MTP::details::SerializedRequest request,
		mtpTypeId type,
		int account,
		Fn<void()> proceed);
	[[nodiscard]] std::vector<QString> requestOrder(mtpTypeId type) const;
	void rebuildRequestHooks();

	[[nodiscard]] Plugin *lookup(const QString &id);
	[[nodiscard]] const Plugin *lookup(const QString &id) const;
	[[nodiscard]] bool allowed(
		const Plugin &plugin,
		const QString &permission) const;
	[[nodiscard]] Info infoFor(const Plugin &plugin) const;

	std::map<QString, std::unique_ptr<Plugin>> _plugins;
	std::map<QString, std::unique_ptr<Group>> _groups;
	std::unique_ptr<Host> _checker;
	std::map<not_null<History*>, SendQueue> _sends;
	base::flat_set<mtpTypeId> _hookedTypes;
	base::flat_map<mtpRequestId, TrackedRequest> _tracked;
	base::flat_set<Main::Account*> _subscribed;
	rpl::event_stream<> _changes;
	rpl::event_stream<QString> _settingsReloads;
	rpl::lifetime _lifetime;
	QTimer _saveTimer;
	QTimer _startingTimer;
	QTimer _actingTimer;
	QTimer _processorTimer;
	QTimer _checkerTimer;
	QString _acting;
	QString _recent;
	int _failedStarts = 0;
	bool _starting = false;
	bool _enabled = false;
	bool _paused = false;
	bool _accepted = false;
	bool _started = false;
	bool _finished = false;

};

std::unique_ptr<Manager> Global;

void Manager::start() {
	readState();
	scan();
	checkCrash();
	applyBlocks();

	_saveTimer.setSingleShot(true);
	connect(&_saveTimer, &QTimer::timeout, this, [=] { saveState(); });
	_startingTimer.setSingleShot(true);
	connect(&_startingTimer, &QTimer::timeout, this, [=] {
		_starting = false;
		_failedStarts = 0;
		writeMarker();
	});
	_actingTimer.setSingleShot(true);
	connect(&_actingTimer, &QTimer::timeout, this, [=] {
		_acting = QString();
		writeMarker();
	});

	_checkerTimer.setSingleShot(true);
	connect(&_checkerTimer, &QTimer::timeout, this, [=] {
		_checker = nullptr;
	});
	connect(&_processorTimer, &QTimer::timeout, this, [=] {
		checkProcessor();
	});

	Core::App().domain().activeSessionValue(
	) | rpl::filter([](Main::Session *session) {
		return session != nullptr;
	}) | rpl::on_next([=] {
		subscribeToAccounts();
		if (!std::exchange(_started, true)) {
			_paused = YoruRemote::Disabled(u"plugins"_q);
			if (_enabled && !_paused) {
				startAll();
			}
		} else {
			for (const auto &[id, plugin] : _plugins) {
				call(id, u"account"_q, {
					{ u"accounts"_q, AccountsJson() },
					{ u"active"_q, ActiveIndex() },
				});
			}
		}
	}, _lifetime);

	YoruRemote::Changes() | rpl::on_next([=] {
		applyBlocks();
		setPaused(YoruRemote::Disabled(u"plugins"_q));
		_changes.fire({});
	}, _lifetime);

	Core::App().domain().accountsChanges(
	) | rpl::on_next([=] {
		subscribeToAccounts();
	}, _lifetime);
}

void Manager::finish() {
	if (std::exchange(_finished, true)) {
		return;
	}
	RemoveMarker();
	_lifetime.destroy();
	for (const auto &[id, plugin] : _plugins) {
		if (std::exchange(plugin->suspected, 0)) {
			_saveTimer.start(0);
		}
	}
	if (_saveTimer.isActive()) {
		_saveTimer.stop();
		saveState();
	}
	_checker = nullptr;
	_sends.clear();
	stopAll();
}

void Manager::readState() {
	const auto state = ReadObject(StateFile());
	_enabled = state.value(u"enabled"_q).toBool();
	_accepted = state.value(u"accepted"_q).toBool();
	const auto plugins = state.value(u"plugins"_q).toObject();
	for (auto i = plugins.begin(); i != plugins.end(); ++i) {
		const auto object = i.value().toObject();
		auto plugin = std::make_unique<Plugin>();
		plugin->meta.id = i.key();
		plugin->enabled = object.value(u"enabled"_q).toBool();
		plugin->error = object.value(u"error"_q).toString();
		plugin->approvedHash = object.value(u"hash"_q).toString();
		plugin->suspected = object.value(u"suspected"_q).toInt();
		plugin->permissions = ToStrings(object.value(u"permissions"_q));
		plugin->isolate = object.value(u"isolate"_q).toBool();
		plugin->settings = object.value(u"settings"_q).toObject();
		for (const auto &name : ToStrings(object.value(u"granted"_q))) {
			plugin->granted.emplace(name);
		}
		_plugins.emplace(i.key(), std::move(plugin));
	}
}

void Manager::saveState() {
	auto plugins = QJsonObject();
	for (const auto &[id, plugin] : _plugins) {
		auto granted = QJsonArray();
		for (const auto &name : plugin->granted) {
			granted.push_back(name);
		}
		plugins.insert(id, QJsonObject{
			{ u"enabled"_q, plugin->enabled },
			{ u"error"_q, plugin->error },
			{ u"hash"_q, plugin->approvedHash },
			{ u"suspected"_q, plugin->suspected },
			{ u"permissions"_q, QJsonArray::fromStringList(plugin->permissions) },
			{ u"granted"_q, granted },
			{ u"isolate"_q, plugin->isolate },
			{ u"settings"_q, plugin->settings },
		});
	}
	WriteObject(StateFile(), {
		{ u"enabled"_q, _enabled },
		{ u"accepted"_q, _accepted },
		{ u"plugins"_q, plugins },
	});
}

void Manager::scan() {
	auto found = base::flat_set<QString>();
	const auto folder = QDir(RootPath());
	const auto files = folder.entryInfoList(
		{ u"*.plugin"_q },
		QDir::Files,
		QDir::Name);
	for (const auto &info : files) {
		if (info.size() > kMaxFileSize) {
			continue;
		}
		auto file = QFile(info.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const auto source = file.readAll();
		const auto parsed = Ui::ParsePluginMetadata(source);
		if (parsed.id.isEmpty() || found.contains(parsed.id)) {
			continue;
		}
		found.emplace(parsed.id);
		auto &plugin = _plugins[parsed.id];
		if (!plugin) {
			plugin = std::make_unique<Plugin>();
		}
		plugin->meta = Metadata{
			.id = parsed.id,
			.name = parsed.name,
			.description = parsed.description,
			.author = parsed.author,
			.version = parsed.version,
		};
		plugin->path = info.absoluteFilePath();
		const auto hash = HashOf(source);
		if (plugin->group.isEmpty()) {
			plugin->source = source;
			plugin->hash = hash;
			if (plugin->hash != plugin->approvedHash) {
				plugin->enabled = false;
			}
		}
	}
	for (auto i = begin(_plugins); i != end(_plugins);) {
		if (!found.contains(i->first)) {
			shutdown(*i->second);
			i = _plugins.erase(i);
		} else {
			++i;
		}
	}
}

void Manager::checkCrash() {
	const auto marker = ReadObject(MarkerFile());
	const auto proven = CrashedAfter(
		QFileInfo(MarkerFile()).lastModified());
	RemoveMarker();
	if (marker.isEmpty() || !_enabled) {
		return;
	}
	const auto acting = marker.value(u"acting"_q).toString();
	const auto recent = marker.value(u"recent"_q).toString();
	const auto starting = marker.value(u"starting"_q).toBool();
	_failedStarts = marker.value(u"failed"_q).toInt() + (starting ? 1 : 0);
	const auto guilty = !acting.isEmpty()
		? acting
		: starting
		? recent
		: QString();
	const auto plugin = lookup(guilty);
	if (plugin && !proven && !plugin->suspected) {
		plugin->suspected = 1;
		LOG(("Plugins: the client was closed while %1 was active."
			).arg(guilty));
	} else if (plugin) {
		plugin->suspected = 0;
		plugin->enabled = false;
		plugin->error = u"client"_q;
		LOG(("Plugins: %1 disabled after a client crash.").arg(guilty));
		ShowNoticeLater(tr::ayu_PluginsDisabledAfterCrash(
			tr::now,
			lt_name,
			plugin->meta.name));
	} else if (_failedStarts >= 2) {
		_enabled = false;
		_failedStarts = 0;
		LOG(("Plugins: all disabled after repeated client crashes."));
		ShowNoticeLater(tr::ayu_PluginsAllDisabledAfterCrash(tr::now));
	}
	saveState();
}

void Manager::writeMarker() {
	if (_finished || !_enabled || _paused) {
		return;
	}
	WriteObject(MarkerFile(), {
		{ u"acting"_q, _acting },
		{ u"recent"_q, _recent },
		{ u"starting"_q, _starting },
		{ u"failed"_q, _failedStarts },
	});
}

void Manager::acting(const QString &id) {
	_actingTimer.start(kActingPeriod);
	if (_acting != id) {
		_acting = id;
		writeMarker();
	}
}

void Manager::applyBlocks() {
	auto changed = false;
	for (const auto &[id, plugin] : _plugins) {
		if (!plugin->enabled || !IsBlocked(plugin->hash)) {
			continue;
		}
		shutdown(*plugin);
		plugin->enabled = false;
		changed = true;
		LOG(("Plugins: %1 is blocked by Yoru.").arg(id));
		ShowNoticeLater(tr::ayu_PluginsBlockedNotice(
			tr::now,
			lt_name,
			plugin->meta.name));
	}
	if (changed) {
		saveState();
	}
}

void Manager::setEnabled(bool enabled) {
	if (_enabled == enabled) {
		return;
	}
	_enabled = enabled;
	if (enabled) {
		if (_started && !_paused) {
			startAll();
		}
	} else {
		stopAll();
		RemoveMarker();
	}
	saveState();
	_changes.fire({});
}

void Manager::setPaused(bool paused) {
	if (!_started || _paused == paused) {
		return;
	}
	_paused = paused;
	if (_enabled) {
		if (paused) {
			stopAll();
			RemoveMarker();
		} else {
			startAll();
		}
	}
	_changes.fire({});
}

void Manager::accept() {
	_accepted = true;
	saveState();
}

void Manager::startAll() {
	if (!RuntimeReady() || !UpdateSdk()) {
		return;
	}
	_starting = true;
	_startingTimer.start(kStartingPeriod);
	writeMarker();
	for (const auto &[id, plugin] : _plugins) {
		if (plugin->enabled && plugin->group.isEmpty()) {
			launch(*plugin);
		}
	}
	_changes.fire({});
}

void Manager::stopAll() {
	_processorTimer.stop();
	auto stopping = std::vector<std::unique_ptr<Host>>();
	for (auto &[key, group] : base::take(_groups)) {
		group->host->stop();
		stopping.push_back(std::move(group->host));
	}
	for (const auto &[id, plugin] : _plugins) {
		resetRuntime(*plugin);
	}
	if (!_finished) {
		for (auto &host : stopping) {
			const auto raw = host.release();
			QTimer::singleShot(3000, raw, [=] { delete raw; });
		}
		return;
	}
	const auto till = crl::now() + kQuitTimeout;
	for (const auto &host : stopping) {
		host->wait(std::max(till - crl::now(), crl::time(0)));
	}
}

Group *Manager::ensureGroup(const QString &key) {
	const auto i = _groups.find(key);
	if (i != end(_groups)) {
		return i->second.get();
	}
	auto paths = QStringList();
	auto network = false;
	for (const auto &[id, plugin] : _plugins) {
		if (plugin->enabled && GroupKey(*plugin) == key) {
			paths.push_back(PluginDataPath(id));
			network = network || allowed(*plugin, u"network"_q);
		}
	}
	auto group = std::make_unique<Group>();
	group->host = std::make_unique<Host>(
		HostConfig{
			.key = key,
			.workPath = DataPath() + u".work/"_q + HashOf(key.toUtf8()).left(16),
			.paths = paths,
			.network = network,
		},
		[=](
				const QString &id,
				const QString &method,
				const QJsonObject &args) {
			command(id, method, args);
		},
		[=](
				const QString &id,
				const QString &method,
				const QJsonObject &args,
				Host::Reply reply) {
			ask(id, method, args, std::move(reply));
		},
		[=](const QString &reason, const QStringList &suspects) {
			crl::on_main(this, [=] { died(key, reason, suspects); });
		});
	if (!group->host->start()) {
		return nullptr;
	}
	if (!_processorTimer.isActive()) {
		_processorTimer.start(kProcessorCheck);
	}
	return _groups.emplace(key, std::move(group)).first->second.get();
}

void Manager::releaseGroup(const QString &key) {
	const auto i = _groups.find(key);
	if (i == end(_groups)) {
		return;
	}
	const auto raw = i->second->host.release();
	_groups.erase(i);
	raw->stop();
	QTimer::singleShot(3000, raw, [=] { delete raw; });
	if (_groups.empty()) {
		_processorTimer.stop();
	}
}

void Manager::restartGroup(const QString &key) {
	const auto i = _groups.find(key);
	if (i == end(_groups)) {
		return;
	}
	const auto plugins = i->second->plugins;
	releaseGroup(key);
	for (const auto &id : plugins) {
		if (const auto plugin = lookup(id)) {
			resetRuntime(*plugin);
		}
	}
	for (const auto &id : plugins) {
		const auto plugin = lookup(id);
		if (plugin && plugin->enabled && plugin->group.isEmpty()) {
			launch(*plugin);
		}
	}
	_changes.fire({});
}

void Manager::launch(Plugin &plugin) {
	const auto id = plugin.meta.id;
	const auto key = GroupKey(plugin);
	const auto data = PluginDataPath(id);
	const auto group = ensureGroup(key);
	if (!group) {
		disable(plugin, u"start"_q);
		return;
	}
	plugin.loaded = false;
	plugin.group = key;
	group->plugins.push_back(id);
	if (!group->host->allow(data)) {
		restartGroup(key);
		return;
	}
	auto granted = QJsonArray();
	for (const auto &name : plugin.granted) {
		granted.push_back(name);
	}
	group->host->call(id, u"load"_q, {
		{ u"source"_q, QString::fromUtf8(plugin.source) },
		{ u"path"_q, QFileInfo(plugin.path).fileName() },
		{ u"plugin_id"_q, id },
		{ u"data_dir"_q, QDir::toNativeSeparators(QDir(data).absolutePath()) },
		{ u"settings"_q, plugin.settings },
		{ u"accounts"_q, AccountsJson() },
		{ u"active"_q, ActiveIndex() },
		{ u"language"_q, Lang::GetInstance().id().left(2) },
		{ u"version"_q, QString::fromLatin1(AppVersionStr) },
		{ u"granted"_q, granted },
	}, [=](const QJsonValue &result, const QString &error) {
		const auto plugin = lookup(id);
		if (!plugin || plugin->group != key || error == u"stopped"_q) {
			return;
		} else if (!error.isEmpty()) {
			addLog(*plugin, error, u"error"_q);
			crl::on_main(this, [=] {
				const auto plugin = lookup(id);
				if (plugin && plugin->group == key) {
					disable(*plugin, u"load"_q);
				}
			});
			return;
		}
		plugin->loaded = true;
		plugin->hasSettings = result.toObject().value(u"settings"_q).toBool();
		_changes.fire({});
	}, kLoadTimeout);
}

void Manager::resetRuntime(Plugin &plugin) {
	plugin.group = QString();
	plugin.loaded = false;
	plugin.sendHook = false;
	plugin.requestHooks.clear();
	plugin.updateHooks.clear();
	plugin.menu.clear();
	plugin.menuPlaces.clear();
	rebuildRequestHooks();
	CloseDialogs(plugin.meta.id);
}

void Manager::shutdown(Plugin &plugin) {
	const auto key = plugin.group;
	const auto id = plugin.meta.id;
	if (key.isEmpty()) {
		return;
	}
	resetRuntime(plugin);
	const auto i = _groups.find(key);
	if (i == end(_groups)) {
		return;
	}
	auto &plugins = i->second->plugins;
	plugins.erase(ranges::remove(plugins, id), end(plugins));
	if (plugins.empty()) {
		releaseGroup(key);
		return;
	}
	const auto host = QPointer<Host>(i->second->host.get());
	host->call(QString(), u"drop"_q, { { u"plugin"_q, id } }, [=](
			const QJsonValue &left,
			const QString &error) {
		if (left.toInt() > 0 || error == u"timeout"_q) {
			crl::on_main(this, [=] {
				const auto i = _groups.find(key);
				if (i != end(_groups) && i->second->host.get() == host) {
					restartGroup(key);
				}
			});
		}
	}, kSettingsTimeout);
}

void Manager::died(
		const QString &key,
		const QString &reason,
		const QStringList &suspects) {
	const auto i = _groups.find(key);
	if (i == end(_groups)) {
		return;
	}
	const auto plugins = i->second->plugins;
	const auto alone = (plugins.size() == 1);
	releaseGroup(key);
	auto again = std::vector<QString>();
	auto found = false;
	const auto now = crl::now();
	for (const auto &id : plugins) {
		const auto plugin = lookup(id);
		if (!plugin) {
			continue;
		}
		const auto suspect = alone
			|| suspects.isEmpty()
			|| suspects.contains(id);
		const auto loaded = plugin->loaded;
		resetRuntime(*plugin);
		if (!suspect) {
			again.push_back(id);
			continue;
		}
		const auto repeated = plugin->crashed
			&& (now - plugin->crashed < kRestartPeriod);
		const auto guilty = alone || (suspects.size() == 1);
		addLog(
			*plugin,
			guilty
				? (u"The plugin process stopped: "_q + reason)
				: u"Restarted separately to find the faulty plugin."_q,
			guilty ? u"error"_q : u"info"_q);
		if (guilty && (repeated || !loaded || reason != u"crash"_q)) {
			found = true;
			disable(*plugin, reason);
			ShowNoticeLater(tr::ayu_PluginsStopped(
				tr::now,
				lt_name,
				plugin->meta.name));
			continue;
		}
		if (guilty) {
			plugin->crashed = now;
		}
		plugin->split = true;
		again.push_back(id);
	}
	for (const auto &id : again) {
		const auto plugin = lookup(id);
		if (plugin && plugin->enabled && plugin->group.isEmpty()) {
			launch(*plugin);
		}
	}
	if (found) {
		regroup();
	}
	_changes.fire({});
}

void Manager::regroup() {
	for (const auto &[id, plugin] : _plugins) {
		if (!plugin->split || plugin->crashed) {
			continue;
		}
		const auto active = !plugin->group.isEmpty();
		if (active) {
			shutdown(*plugin);
		}
		plugin->split = false;
		if (active && plugin->enabled) {
			launch(*plugin);
		}
	}
}

void Manager::checkProcessor() {
	for (const auto &[key, group] : _groups) {
		group->host->call(QString(), u"cpu"_q, {}, [=, key = key](
				const QJsonValue &value,
				const QString &error) {
			if (error.isEmpty()) {
				crl::on_main(this, [=] {
					processorChecked(key, value.toInteger());
				});
			}
		}, kSettingsTimeout);
	}
}

void Manager::processorChecked(const QString &key, int64 time) {
	const auto i = _groups.find(key);
	if (i == end(_groups)) {
		return;
	}
	const auto group = i->second.get();
	const auto was = std::exchange(group->processorTime, time);
	const auto busy = (was >= 0)
		&& (time - was > kProcessorCheck * kProcessorShare);
	group->busy = busy ? (group->busy + 1) : 0;
	if (group->busy >= kMaxBusyChecks) {
		died(key, u"processor"_q, {});
	}
}

void Manager::disable(Plugin &plugin, const QString &error) {
	shutdown(plugin);
	plugin.enabled = false;
	plugin.error = error;
	saveState();
	_changes.fire({});
}

void Manager::subscribeToAccounts() {
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		const auto raw = account.get();
		if (!_subscribed.emplace(raw).second) {
			continue;
		}
		raw->lifetime().add(crl::guard(this, [=] {
			_subscribed.remove(raw);
		}));
		raw->sessionValue(
		) | rpl::filter([](Main::Session *session) {
			return session != nullptr;
		}) | rpl::on_next([=](Main::Session *session) {
			subscribeToSession(session);
		}, raw->lifetime());
	}
}

void Manager::subscribeToSession(not_null<Main::Session*> session) {
	session->data().newItemAdded(
	) | rpl::on_next(crl::guard(this, [=](not_null<HistoryItem*> item) {
		newItem(item);
	}), session->lifetime());
}

void Manager::newItem(not_null<HistoryItem*> item) {
	const auto peer = item->history()->peer;
	if (!item->isRegular()
		|| peer->isServiceUser()
		|| AyuSync::IsSyncPeer(peer)
		|| ranges::none_of(_plugins, [](const auto &pair) {
			return !pair.second->updateHooks.empty();
		})) {
		return;
	}
	const auto account = AccountIndex(&item->history()->session());
	const auto message = MessageToJson(item, account);
	const auto name = peer->isChannel()
		? u"TL_updateNewChannelMessage"_q
		: u"TL_updateNewMessage"_q;
	for (const auto &[id, plugin] : _plugins) {
		if (!plugin->updateHooks.empty()
			&& allowed(*plugin, u"incoming"_q)) {
			call(id, u"update"_q, {
				{ u"account"_q, account },
				{ u"name"_q, name },
				{ u"message"_q, message },
			});
		}
	}
}

Plugin *Manager::lookup(const QString &id) {
	const auto i = _plugins.find(id);
	return (i != end(_plugins)) ? i->second.get() : nullptr;
}

const Plugin *Manager::lookup(const QString &id) const {
	const auto i = _plugins.find(id);
	return (i != end(_plugins)) ? i->second.get() : nullptr;
}

bool Manager::allowed(
		const Plugin &plugin,
		const QString &permission) const {
	return plugin.granted.contains(permission);
}

Info Manager::infoFor(const Plugin &plugin) const {
	auto granted = QStringList();
	for (const auto &name : plugin.granted) {
		granted.push_back(name);
	}
	return {
		.meta = plugin.meta,
		.permissions = plugin.permissions,
		.granted = granted,
		.error = plugin.error,
		.trust = ComputeTrust(plugin.hash, plugin.meta.author),
		.approved = (plugin.hash == plugin.approvedHash),
		.enabled = plugin.enabled,
		.running = plugin.loaded,
		.hasSettings = plugin.hasSettings,
	};
}

std::vector<Info> Manager::list() {
	scan();
	auto result = std::vector<Info>();
	for (const auto &[id, plugin] : _plugins) {
		result.push_back(infoFor(*plugin));
	}
	ranges::sort(result, [](const Info &a, const Info &b) {
		return a.meta.name.compare(b.meta.name, Qt::CaseInsensitive) < 0;
	});
	return result;
}

std::optional<Info> Manager::find(const QString &id) const {
	const auto plugin = lookup(id);
	return plugin ? infoFor(*plugin) : std::optional<Info>();
}

QStringList Manager::log(const QString &id) const {
	const auto plugin = lookup(id);
	return plugin ? plugin->log : QStringList();
}

QString Manager::filePath(const QString &id) const {
	const auto plugin = lookup(id);
	return plugin ? plugin->path : QString();
}

void Manager::check(
		const QByteArray &source,
		Fn<void(std::optional<Verdict>)> done) {
	if (!RuntimeReady() || !UpdateSdk()) {
		done(std::nullopt);
		return;
	}
	if (!_checker) {
		_checker = std::make_unique<Host>(
			HostConfig{
				.key = u"check"_q,
				.workPath = DataPath() + u".work/check"_q,
			},
			[](
					const QString &,
					const QString &method,
					const QJsonObject &args) {
				if (method == u"log"_q) {
					LOG(("Plugins Check: %1"
						).arg(args.value(u"text"_q).toString()));
				}
			},
			[](
					const QString &,
					const QString &,
					const QJsonObject &,
					Host::Reply reply) {
				reply({}, u"permission"_q);
			},
			[=](const QString &, const QStringList &) {
				crl::on_main(this, [=] { _checker = nullptr; });
			});
		if (!_checker->start()) {
			_checker = nullptr;
			done(std::nullopt);
			return;
		}
	}
	_checkerTimer.start(kCheckerPeriod);
	_checker->call(QString(), u"check"_q, {
		{ u"source"_q, QString::fromUtf8(source) },
	}, [=](const QJsonValue &value, const QString &error) {
		if (!error.isEmpty()) {
			done(std::nullopt);
			return;
		}
		const auto object = value.toObject();
		auto result = Verdict{
			.verdict = object.value(u"verdict"_q).toString(),
			.desktop = object.value(u"desktop"_q).toString(),
			.isolate = object.value(u"isolate"_q).toBool(),
			.permissions = ToStrings(object.value(u"permissions"_q)),
			.reasons = ToStrings(object.value(u"reasons"_q)),
			.hosts = ToStrings(object.value(u"hosts"_q)),
		};
		for (const auto &item : object.value(u"findings"_q).toArray()) {
			const auto finding = item.toObject();
			result.findings.push_back({
				.level = finding.value(u"level"_q).toString(),
				.code = finding.value(u"code"_q).toString(),
				.detail = finding.value(u"detail"_q).toString(),
				.line = finding.value(u"line"_q).toInt(),
			});
		}
		done(std::move(result));
	});
}

bool Manager::install(
		const Metadata &meta,
		const QByteArray &source,
		const Verdict &verdict) {
	if (source.size() > kMaxFileSize
		|| IsBlocked(HashOf(source))
		|| !QDir().mkpath(RootPath())) {
		return false;
	}
	const auto was = lookup(meta.id);
	const auto path = (was && !was->path.isEmpty())
		? was->path
		: QDir(RootPath()).absoluteFilePath(meta.id + u".plugin"_q);
	if (was) {
		shutdown(*was);
	}
	auto file = QSaveFile(path);
	if (!file.open(QIODevice::WriteOnly)
		|| file.write(source) != source.size()
		|| !file.commit()) {
		return false;
	}
	auto &plugin = _plugins[meta.id];
	if (!plugin) {
		plugin = std::make_unique<Plugin>();
	}
	const auto known = base::flat_set<QString>(
		plugin->permissions.begin(),
		plugin->permissions.end());
	plugin->meta = meta;
	plugin->path = path;
	plugin->source = source;
	plugin->hash = plugin->approvedHash = HashOf(source);
	plugin->error = QString();
	plugin->crashed = 0;
	plugin->isolate = verdict.isolate;
	plugin->permissions = verdict.permissions;
	auto granted = base::flat_set<QString>();
	for (const auto &name : verdict.permissions) {
		if (!known.contains(name) || plugin->granted.contains(name)) {
			granted.emplace(name);
		}
	}
	plugin->granted = std::move(granted);
	setPluginEnabled(meta.id, true);
	return true;
}

void Manager::remove(const QString &id, bool withData) {
	const auto plugin = lookup(id);
	if (!plugin) {
		return;
	}
	shutdown(*plugin);
	const auto path = plugin->path;
	_plugins.erase(id);
	QFile::remove(path);
	QTimer::singleShot(4000, this, [=] {
		if (lookup(id)) {
			return;
		}
		ForgetSandbox(SoloKey(id));
		if (withData) {
			QDir(PluginDataPath(id)).removeRecursively();
		}
	});
	saveState();
	_changes.fire({});
}

void Manager::setPluginEnabled(const QString &id, bool enabled) {
	const auto plugin = lookup(id);
	if (!plugin
		|| (enabled
			&& (plugin->hash != plugin->approvedHash
				|| IsBlocked(plugin->hash)))) {
		return;
	}
	plugin->enabled = enabled;
	if (enabled) {
		plugin->error = QString();
		plugin->crashed = 0;
		plugin->suspected = 0;
		_recent = id;
		if (_enabled
			&& !_paused
			&& plugin->group.isEmpty()
			&& RuntimeReady()
			&& UpdateSdk()) {
			_starting = true;
			_startingTimer.start(kStartingPeriod);
			writeMarker();
			launch(*plugin);
		}
	} else {
		shutdown(*plugin);
	}
	saveState();
	_changes.fire({});
}

void Manager::setPermission(
		const QString &id,
		const QString &name,
		bool allowed) {
	const auto plugin = lookup(id);
	if (!plugin || plugin->granted.contains(name) == allowed) {
		return;
	}
	if (allowed) {
		plugin->granted.emplace(name);
	} else {
		plugin->granted.remove(name);
	}
	saveState();
	if (!plugin->group.isEmpty()) {
		shutdown(*plugin);
		launch(*plugin);
	}
	_changes.fire({});
}

void Manager::call(
		const QString &id,
		const QString &method,
		const QJsonObject &args,
		Host::Reply reply,
		crl::time timeout) {
	const auto plugin = lookup(id);
	const auto i = plugin ? _groups.find(plugin->group) : end(_groups);
	if (i == end(_groups) || !plugin->loaded) {
		if (reply) {
			reply({}, u"stopped"_q);
		}
		return;
	}
	i->second->host->call(id, method, args, std::move(reply), timeout);
}

void Manager::changeSetting(
		const QString &id,
		const QString &key,
		const QJsonValue &value,
		int callback) {
	const auto plugin = lookup(id);
	if (!plugin) {
		return;
	}
	plugin->settings.insert(key, value);
	_saveTimer.start(500);
	call(id, u"setting_changed"_q, {
		{ u"key"_q, key },
		{ u"value"_q, value },
		{ u"callback"_q, callback },
	});
}

void Manager::addLog(
		Plugin &plugin,
		const QString &text,
		const QString &level) {
	const auto prefix = (level.isEmpty() || level == u"info"_q)
		? QString()
		: ('[' + level + u"] "_q);
	plugin.log.push_back(prefix + text.trimmed());
	while (plugin.log.size() > kMaxLogLines) {
		plugin.log.pop_front();
	}
}

void Manager::command(
		const QString &id,
		const QString &method,
		const QJsonObject &args) {
	const auto plugin = lookup(id);
	if (!plugin) {
		return;
	}
	const auto string = [&](const QString &key) {
		return args.value(key).toString();
	};
	if (method == u"log"_q) {
		addLog(*plugin, string(u"text"_q), string(u"level"_q));
		return;
	} else if (method == u"ready"_q) {
		return;
	}
	acting(id);
	if (method == u"hook_send"_q) {
		plugin->sendHook = true;
		plugin->sendPriority = args.value(u"priority"_q).toInt();
	} else if (method == u"hook_tl"_q) {
		const auto name = string(u"name"_q);
		if (args.value(u"updates"_q).toBool()) {
			plugin->updateHooks.emplace(name);
		}
		auto types = base::flat_set<mtpTypeId>();
		for (const auto &value : args.value(u"ids"_q).toArray()) {
			const auto type = mtpTypeId(value.toInteger());
			if (RequestAllowed(type)) {
				types.emplace(type);
			}
		}
		if (!types.empty()) {
			plugin->requestHooks[name] = std::move(types);
			rebuildRequestHooks();
		}
	} else if (method == u"unhook_tl"_q) {
		plugin->requestHooks.remove(string(u"name"_q));
		plugin->updateHooks.remove(string(u"name"_q));
		rebuildRequestHooks();
	} else if (method == u"add_menu_item"_q) {
		addMenuItem(*plugin, args);
	} else if (method == u"remove_menu_item"_q) {
		const auto i = ranges::find(
			plugin->menu,
			string(u"key"_q),
			&MenuItem::key);
		if (i != end(plugin->menu)) {
			const auto index = i - begin(plugin->menu);
			plugin->menuPlaces.erase(begin(plugin->menuPlaces) + index);
			plugin->menu.erase(i);
		}
	} else if (method == u"toast"_q) {
		const auto callback = args.value(u"callback"_q).toInt();
		ShowToast(
			plugin->meta.name,
			string(u"kind"_q),
			string(u"text"_q),
			string(u"button"_q),
			callback
				? crl::guard(this, [=] { RunCallback(id, callback); })
				: Fn<void()>(),
			args.value(u"duration"_q).toInt());
	} else if (method == u"copy"_q) {
		QGuiApplication::clipboard()->setText(string(u"text"_q));
	} else if (method == u"open_url"_q) {
		openLink(*plugin, string(u"url"_q));
	} else if (method == u"send"_q) {
		send(*plugin, args);
	} else if (method == u"edit"_q) {
		if (allowed(*plugin, u"send"_q)) {
			edit(args);
		}
	} else if (method == u"set_setting"_q) {
		const auto value = args.value(u"value"_q);
		if (value.isNull()) {
			plugin->settings.remove(string(u"key"_q));
		} else {
			plugin->settings.insert(string(u"key"_q), value);
		}
		_saveTimer.start(500);
		if (args.value(u"reload"_q).toBool()) {
			_settingsReloads.fire_copy(id);
		}
	} else if (method == u"reload_settings"_q) {
		_settingsReloads.fire_copy(id);
	} else if (method == u"open_settings"_q) {
		ShowPluginBox(id);
	} else if (method == u"dialog"_q) {
		ShowDialog(
			id,
			args.value(u"number"_q).toInt(),
			args.value(u"data"_q).toObject());
	} else if (method == u"dialog_update"_q) {
		UpdateDialog(
			id,
			args.value(u"number"_q).toInt(),
			args.value(u"data"_q).toObject());
	} else if (method == u"dialog_close"_q) {
		CloseDialog(id, args.value(u"number"_q).toInt());
	}
}

void Manager::openLink(Plugin &plugin, const QString &url) {
	const auto now = crl::now();
	const auto parsed = QUrl(url);
	const auto scheme = parsed.scheme().toLower();
	if ((scheme != u"https"_q && scheme != u"http"_q && scheme != u"tg"_q)
		|| (plugin.linkShown && now - plugin.linkShown < 2000)) {
		return;
	}
	plugin.linkShown = now;
	ShowLinkConfirm(plugin.meta.name, url);
}

void Manager::addMenuItem(Plugin &plugin, const QJsonObject &args) {
	const auto name = args.value(u"menu"_q).toString();
	const auto place = (name == u"MESSAGE_CONTEXT_MENU"_q)
		? MenuPlace::Message
		: (name == u"CHAT_ACTION_MENU"_q || name == u"PROFILE_ACTION_MENU"_q)
		? MenuPlace::Chat
		: MenuPlace::Drawer;
	const auto key = args.value(u"key"_q).toString();
	const auto item = MenuItem{
		.plugin = plugin.meta.id,
		.key = key,
		.text = args.value(u"text"_q).toString().simplified().left(64),
		.priority = args.value(u"priority"_q).toInt(),
		.callback = args.value(u"callback"_q).toInt(),
	};
	const auto i = ranges::find(plugin.menu, key, &MenuItem::key);
	if (i != end(plugin.menu)) {
		plugin.menuPlaces[i - begin(plugin.menu)] = place;
		*i = item;
	} else if (plugin.menu.size() < 32) {
		plugin.menu.push_back(item);
		plugin.menuPlaces.push_back(place);
	}
}

std::vector<MenuItem> Manager::menuItems(MenuPlace place) const {
	auto result = std::vector<MenuItem>();
	for (const auto &[id, plugin] : _plugins) {
		if (!plugin->loaded) {
			continue;
		}
		for (auto i = 0; i != int(plugin->menu.size()); ++i) {
			if (plugin->menuPlaces[i] == place) {
				result.push_back(plugin->menu[i]);
			}
		}
	}
	ranges::stable_sort(result, ranges::greater(), &MenuItem::priority);
	return result;
}

void Manager::send(Plugin &plugin, const QJsonObject &args) {
	if (!allowed(plugin, u"send"_q)) {
		addLog(plugin, u"Sending messages is not allowed."_q, u"error"_q);
		return;
	}
	const auto session = SessionByIndex(args.value(u"account"_q).toInt());
	const auto peer = session
		? PeerFromDialogId(session, args.value(u"peer"_q).toInteger())
		: nullptr;
	if (!peer) {
		addLog(plugin, u"The chat to send to was not found."_q, u"error"_q);
		return;
	}
	const auto now = crl::now();
	plugin.sends.erase(
		ranges::remove_if(plugin.sends, [&](crl::time when) {
			return (now - when > kSendPeriod);
		}),
		end(plugin.sends));
	if (int(plugin.sends.size()) >= kMaxSends) {
		addLog(
			plugin,
			u"Too many messages in a minute, the rest is skipped."_q,
			u"error"_q);
		return;
	}
	plugin.sends.push_back(now);

	const auto history = session->data().history(peer);
	auto options = Api::SendOptions();
	options.silent = args.value(u"silent"_q).toBool();
	options.scheduled = TimeId(args.value(u"date"_q).toInteger());
	auto action = Api::SendAction(history, options);
	action.clearDraft = false;
	if (const auto reply = args.value(u"reply_to"_q).toInteger()) {
		action.replyTo.messageId = FullMsgId(peer->id, MsgId(reply));
	}
	const auto text = TextFromJson(
		args.value(u"message"_q).toString(),
		args.value(u"entities"_q).toArray());
	const auto tags = TextWithTags{
		text.text,
		TextUtilities::ConvertEntitiesToTextTags(text.entities),
	};
	const auto path = args.value(u"path"_q).toString();
	if (path.isEmpty()) {
		if (text.text.trimmed().isEmpty()) {
			return;
		}
		auto message = Api::MessageToSend(action);
		message.textWithTags = tags;
		message.pluginsPassed = true;
		session->api().sendMessage(std::move(message));
		return;
	}
	const auto real = QFileInfo(path).canonicalFilePath();
	const auto folder = QFileInfo(
		PluginDataPath(plugin.meta.id)).canonicalFilePath();
	if (real.isEmpty()
		|| folder.isEmpty()
		|| !real.startsWith(folder + '/', Qt::CaseInsensitive)) {
		addLog(
			plugin,
			u"Only files from the plugin folder can be sent."_q,
			u"error"_q);
		return;
	}
	auto list = Storage::PrepareMediaList(
		QStringList{ real },
		st::sendMediaPreviewSize,
		session->premium());
	if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
		addLog(plugin, u"The file could not be prepared."_q, u"error"_q);
		return;
	}
	list.files.front().caption = tags;
	session->api().sendFiles(
		std::move(list),
		(args.value(u"kind"_q).toString() == u"photo"_q)
			? SendMediaType::Photo
			: SendMediaType::File,
		nullptr,
		action);
}

void Manager::edit(const QJsonObject &args) {
	const auto session = SessionByIndex(args.value(u"account"_q).toInt());
	const auto peer = session
		? PeerFromDialogId(session, args.value(u"peer"_q).toInteger())
		: nullptr;
	const auto item = peer
		? session->data().message(
			peer->id,
			MsgId(args.value(u"id"_q).toInteger()))
		: nullptr;
	if (!item || !item->allowsEdit(base::unixtime::now())) {
		return;
	}
	Api::EditTextMessage(
		item,
		TextFromJson(
			args.value(u"message"_q).toString(),
			args.value(u"entities"_q).toArray()),
		Data::WebPageDraft(),
		Api::SendOptions(),
		[](mtpRequestId) {},
		[](const QString &, mtpRequestId) {},
		false);
}

void Manager::ask(
		const QString &id,
		const QString &method,
		const QJsonObject &args,
		Host::Reply reply) {
	const auto plugin = lookup(id);
	if (!plugin) {
		reply({}, u"stopped"_q);
		return;
	}
	acting(id);
	const auto account = args.value(u"account"_q);
	const auto session = SessionByIndex(
		account.isDouble() ? account.toInt() : ActiveIndex());
	if (!session) {
		reply({}, QString());
		return;
	}
	if (method == u"peer"_q) {
		const auto peer = PeerFromDialogId(
			session,
			args.value(u"id"_q).toInteger());
		reply(peer ? QJsonValue(PeerToJson(peer)) : QJsonValue(), QString());
	} else if (method == u"current_dialog"_q) {
		const auto window = Core::App().activePrimaryWindow();
		const auto controller = window
			? window->sessionController()
			: nullptr;
		const auto peer = controller
			? controller->activeChatCurrent().peer()
			: nullptr;
		reply(peer
			? QJsonValue(qint64(DialogIdFromPeer(peer->id)))
			: QJsonValue(), QString());
	} else if (method == u"dialogs"_q) {
		if (!allowed(*plugin, u"incoming"_q)
			&& !allowed(*plugin, u"requests"_q)) {
			reply({}, u"permission"_q);
			return;
		}
		auto result = QJsonArray();
		const auto list = session->data().chatsList()->indexed();
		for (const auto &row : list->all()) {
			if (const auto history = row->history()) {
				result.push_back(
					qint64(DialogIdFromPeer(history->peer->id)));
			}
		}
		reply(result, QString());
	} else if (method == u"message"_q) {
		if (!allowed(*plugin, u"incoming"_q)) {
			reply({}, u"permission"_q);
			return;
		}
		const auto peer = PeerFromDialogId(
			session,
			args.value(u"peer"_q).toInteger());
		const auto item = (peer && !peer->isServiceUser())
			? session->data().message(
				peer->id,
				MsgId(args.value(u"id"_q).toInteger()))
			: nullptr;
		reply(item
			? QJsonValue(MessageToJson(item, AccountIndex(session)))
			: QJsonValue(), QString());
	} else if (method == u"input_peer"_q) {
		if (!allowed(*plugin, u"requests"_q)) {
			reply({}, u"permission"_q);
			return;
		}
		const auto peer = PeerFromDialogId(
			session,
			args.value(u"id"_q).toInteger());
		if (!peer) {
			reply({}, u"The chat was not found"_q);
			return;
		}
		reply(
			InputPeerToJson(peer, args.value(u"kind"_q).toString()),
			QString());
	} else if (method == u"request"_q) {
		rawRequest(*plugin, args, std::move(reply));
	} else {
		reply({}, u"Unknown method"_q);
	}
}

void Manager::rawRequest(
		Plugin &plugin,
		const QJsonObject &args,
		Host::Reply reply) {
	if (!allowed(plugin, u"requests"_q)) {
		reply({}, u"permission"_q);
		return;
	}
	const auto session = SessionByIndex(args.value(u"account"_q).toInt());
	const auto data = DecodePrimes(args.value(u"data"_q).toString());
	if (!session || data.isEmpty()) {
		reply({}, u"Bad request"_q);
		return;
	}
	const auto type = mtpTypeId(data.front());
	if (!RequestAllowed(type)) {
		reply({}, u"This request is closed for plugins"_q);
		return;
	}
	const auto id = plugin.meta.id;
	const auto callback = args.value(u"callback"_q).toInt();
	auto request = MTP::details::SerializedRequest::Prepare(data.size());
	for (const auto prime : data) {
		request->push_back(prime);
	}
	const Fn<void(QJsonObject)> respond = crl::guard(this, [=](
			QJsonObject result) {
		if (callback) {
			result.insert(u"callback"_q, callback);
			result.insert(u"method"_q, qint64(type));
			call(id, u"response"_q, result);
		}
	});
	const auto requestId = MTP::details::GetNextRequestId();
	session->mtp().sendSerialized(
		requestId,
		std::move(request),
		MTP::ResponseHandler{
			.done = [=](const MTP::Response &response) {
				const auto &buffer = response.reply;
				respond(HasServiceMessages(buffer)
					? QJsonObject{ { u"error"_q, QJsonObject{
						{ u"code"_q, 403 },
						{ u"text"_q, u"SERVICE_MESSAGES_HIDDEN"_q },
					} } }
					: QJsonObject{
						{ u"data"_q, EncodePrimes(
							buffer.constData(),
							buffer.size()) },
					});
				return true;
			},
			.fail = [=](const MTP::Error &error, const MTP::Response &) {
				respond({ { u"error"_q, QJsonObject{
					{ u"code"_q, error.code() },
					{ u"text"_q, error.type() },
				} } });
				return true;
			},
		},
		0,
		0,
		0);
	reply(requestId, QString());
}

bool Manager::interceptSend(
		not_null<Main::Session*> session,
		Api::MessageToSend &message,
		std::optional<MsgId> localMessageId,
		Fn<void(bool)> &finished) {
	if (message.pluginsPassed || message.textWithTags.text.isEmpty()) {
		return false;
	}
	auto hooks = std::vector<std::pair<int, QString>>();
	for (const auto &[id, plugin] : _plugins) {
		if (plugin->loaded
			&& plugin->sendHook
			&& allowed(*plugin, u"outgoing"_q)) {
			hooks.emplace_back(-plugin->sendPriority, id);
		}
	}
	const auto history = message.action.history;
	const auto queued = _sends.find(history);
	if (hooks.empty() && queued == end(_sends)) {
		return false;
	}
	ranges::sort(hooks);
	auto pending = std::make_shared<PendingSend>(PendingSend{
		.session = base::make_weak(session),
		.message = std::move(message),
		.localMessageId = localMessageId,
		.finished = std::move(finished),
	});
	for (const auto &[priority, id] : hooks) {
		pending->order.push_back(id);
	}
	auto &queue = _sends[history];
	queue.push_back(std::move(pending));
	if (queue.size() == 1) {
		processQueue(history);
	}
	return true;
}

void Manager::processQueue(not_null<History*> history) {
	const auto i = _sends.find(history);
	if (i == end(_sends)) {
		return;
	} else if (i->second.empty()) {
		_sends.erase(i);
		return;
	}
	const auto pending = i->second.front();
	const auto session = pending->session.get();
	if (!session) {
		_sends.erase(i);
		return;
	}
	const auto next = [=](bool cancelled) {
		const auto i = _sends.find(history);
		if (i == end(_sends)
			|| i->second.empty()
			|| i->second.front() != pending) {
			return;
		}
		i->second.pop_front();
		if (i->second.empty()) {
			_sends.erase(i);
		}
		sendNow(pending, cancelled);
		processQueue(history);
	};
	if (pending->index >= int(pending->order.size())) {
		next(false);
		return;
	}
	const auto id = pending->order[pending->index++];
	const auto &message = pending->message;
	const auto account = AccountIndex(session);
	auto params = QJsonObject{
		{ u"message"_q, message.textWithTags.text },
		{ u"peer"_q, qint64(DialogIdFromPeer(history->peer->id)) },
		{ u"entities"_q, EntitiesToJson(
			TextUtilities::ConvertTextTagsToEntities(
				message.textWithTags.tags)) },
	};
	const auto reply = session->data().message(
		message.action.replyTo.messageId);
	if (reply && !reply->history()->peer->isServiceUser()) {
		params.insert(u"reply_to"_q, MessageToJson(reply, account));
	}
	call(id, u"send_hook"_q, {
		{ u"account"_q, account },
		{ u"params"_q, params },
	}, crl::guard(this, [=](const QJsonValue &value, const QString &) {
		const auto result = value.toObject();
		const auto action = result.value(u"action"_q).toString();
		if (action == u"cancel"_q) {
			next(true);
			return;
		} else if (action == u"modify"_q) {
			const auto text = TextFromJson(
				result.value(u"message"_q).toString(),
				result.value(u"entities"_q).toArray());
			pending->message.textWithTags = TextWithTags{
				text.text,
				TextUtilities::ConvertEntitiesToTextTags(text.entities),
			};
			if (result.value(u"final"_q).toBool()) {
				next(false);
				return;
			}
		}
		processQueue(history);
	}), kSendTimeout);
}

void Manager::sendNow(
		std::shared_ptr<PendingSend> pending,
		bool cancelled) {
	const auto session = pending->session.get();
	if (!session) {
		return;
	} else if (cancelled
		|| pending->message.textWithTags.text.trimmed().isEmpty()) {
		if (pending->message.action.clearDraft) {
			const auto &replyTo = pending->message.action.replyTo;
			pending->message.action.history->clearCloudDraft(
				replyTo.topicRootId,
				replyTo.monoforumPeerId);
		}
		if (pending->finished) {
			pending->finished(true);
		}
		return;
	}
	pending->message.pluginsPassed = true;
	session->api().sendMessage(
		std::move(pending->message),
		pending->localMessageId,
		std::move(pending->finished));
}

void Manager::rebuildRequestHooks() {
	_hookedTypes.clear();
	for (const auto &[id, plugin] : _plugins) {
		if (!allowed(*plugin, u"requests"_q)) {
			continue;
		}
		for (const auto &[name, types] : plugin->requestHooks) {
			for (const auto type : types) {
				_hookedTypes.emplace(type);
			}
		}
	}
}

std::vector<QString> Manager::requestOrder(mtpTypeId type) const {
	auto result = std::vector<QString>();
	for (const auto &[id, plugin] : _plugins) {
		if (plugin->loaded
			&& allowed(*plugin, u"requests"_q)
			&& ranges::any_of(plugin->requestHooks, [&](const auto &pair) {
				return pair.second.contains(type);
			})) {
			result.push_back(id);
		}
	}
	return result;
}

bool Manager::interceptRequest(
		not_null<MTP::Instance*> instance,
		mtpRequestId requestId,
		const MTP::details::SerializedRequest &request,
		Fn<void()> proceed) {
	constexpr auto kBody = MTP::details::SerializedRequest::kMessageBodyPosition;
	if (_hookedTypes.empty()
		|| QThread::currentThread() != thread()
		|| request->size() <= kBody) {
		return false;
	}
	const auto type = mtpTypeId((*request)[kBody]);
	if (!_hookedTypes.contains(type)) {
		return false;
	}
	const auto session = SessionByInstance(instance);
	if (!session) {
		return false;
	}
	auto order = requestOrder(type);
	if (order.empty()) {
		return false;
	}
	if (_tracked.size() < kMaxTrackedRequests) {
		_tracked[requestId] = { instance.get(), type };
	}
	askRequest(
		std::move(order),
		0,
		instance.get(),
		requestId,
		request,
		type,
		AccountIndex(session),
		std::move(proceed));
	return true;
}

void Manager::askRequest(
		std::vector<QString> order,
		int index,
		QPointer<MTP::Instance> instance,
		mtpRequestId requestId,
		MTP::details::SerializedRequest request,
		mtpTypeId type,
		int account,
		Fn<void()> proceed) {
	constexpr auto kBody = MTP::details::SerializedRequest::kMessageBodyPosition;
	if (!instance) {
		return;
	} else if (index >= int(order.size())) {
		proceed();
		return;
	}
	const auto id = order[index];
	call(id, u"request_hook"_q, {
		{ u"account"_q, account },
		{ u"type"_q, qint64(type) },
		{ u"data"_q, EncodePrimes(
			request->constData() + kBody,
			request->size() - kBody) },
	}, crl::guard(this, [=](const QJsonValue &value, const QString &) {
		const auto result = value.toObject();
		const auto action = result.value(u"action"_q).toString();
		if (action == u"cancel"_q) {
			_tracked.remove(requestId);
			if (instance) {
				instance->cancel(requestId);
			}
			return;
		} else if (action == u"modify"_q) {
			const auto data = DecodePrimes(
				result.value(u"data"_q).toString());
			if (!data.isEmpty() && mtpTypeId(data.front()) == type) {
				auto &buffer = *request;
				buffer.resize(kBody + data.size());
				memcpy(
					buffer.data() + kBody,
					data.constData(),
					data.size() * sizeof(mtpPrime));
			}
		}
		askRequest(
			order,
			index + 1,
			instance,
			requestId,
			request,
			type,
			account,
			proceed);
	}), kRequestTimeout);
}

void Manager::observeResponse(
		not_null<MTP::Instance*> instance,
		const MTP::Response &response) {
	if (_tracked.empty() || QThread::currentThread() != thread()) {
		return;
	}
	const auto i = _tracked.find(response.requestId);
	if (i == end(_tracked) || i->second.instance != instance.get()) {
		return;
	}
	const auto type = i->second.type;
	_tracked.erase(i);
	const auto session = SessionByInstance(instance);
	if (!session
		|| response.reply.isEmpty()
		|| HasServiceMessages(response.reply)) {
		return;
	}
	auto args = QJsonObject{
		{ u"account"_q, AccountIndex(session) },
		{ u"method"_q, qint64(type) },
	};
	if (mtpTypeId(response.reply.front()) == mtpc_rpc_error) {
		const auto error = MTP::Error(response.reply);
		args.insert(u"error"_q, QJsonObject{
			{ u"code"_q, error.code() },
			{ u"text"_q, error.type() },
		});
	} else {
		args.insert(u"data"_q, EncodePrimes(
			response.reply.constData(),
			response.reply.size()));
	}
	for (const auto &id : requestOrder(type)) {
		call(id, u"response_hook"_q, args);
	}
}

} // namespace

void Start() {
	Global = std::make_unique<Manager>();
	Global->start();
}

void Finish() {
	if (Global) {
		Global->finish();
		Global = nullptr;
	}
}

bool Enabled() {
	return Global && Global->enabled();
}

void SetEnabled(bool enabled) {
	if (Global) {
		Global->setEnabled(enabled);
	}
}

bool Accepted() {
	return Global && Global->accepted();
}

void Accept() {
	if (Global) {
		Global->accept();
	}
}

rpl::producer<> Changes() {
	return Global ? Global->changes() : rpl::never<>();
}

rpl::producer<QString> SettingsReloads() {
	return Global ? Global->settingsReloads() : rpl::never<QString>();
}

std::vector<Info> List() {
	return Global ? Global->list() : std::vector<Info>();
}

std::optional<Info> Find(const QString &id) {
	return Global ? Global->find(id) : std::nullopt;
}

QString FilePath(const QString &id) {
	return Global ? Global->filePath(id) : QString();
}

QStringList Log(const QString &id) {
	return Global ? Global->log(id) : QStringList();
}

TrustInfo TrustFor(const QByteArray &source, const QString &author) {
	return ComputeTrust(HashOf(source), author);
}

void Check(
		const QByteArray &source,
		Fn<void(std::optional<Verdict>)> done) {
	if (Global) {
		Global->check(source, std::move(done));
	}
}

bool Install(
		const Metadata &meta,
		const QByteArray &source,
		const Verdict &verdict) {
	return Global && Global->install(meta, source, verdict);
}

void Remove(const QString &id, bool withData) {
	if (Global) {
		Global->remove(id, withData);
	}
}

void SetPluginEnabled(const QString &id, bool enabled) {
	if (Global) {
		Global->setPluginEnabled(id, enabled);
	}
}

void SetPermission(const QString &id, const QString &name, bool allowed) {
	if (Global) {
		Global->setPermission(id, name, allowed);
	}
}

void RequestSettings(
		const QString &id,
		int page,
		Fn<void(QJsonArray)> done) {
	if (Global) {
		Global->call(id, u"settings"_q, { { u"callback"_q, page } }, [=](
				const QJsonValue &value,
				const QString &) {
			done(value.toArray());
		});
	}
}

void ChangeSetting(
		const QString &id,
		const QString &key,
		const QJsonValue &value,
		int callback) {
	if (Global) {
		Global->changeSetting(id, key, value, callback);
	}
}

void RunCallback(const QString &id, int callback) {
	if (Global) {
		Global->call(id, u"callback"_q, { { u"callback"_q, callback } });
	}
}

void DialogEvent(
		const QString &id,
		int number,
		const QString &event,
		const QJsonValue &value) {
	if (Global) {
		Global->call(id, u"dialog"_q, {
			{ u"number"_q, number },
			{ u"event"_q, event },
			{ u"value"_q, value },
		});
	}
}

std::vector<MenuItem> MenuItems(MenuPlace place) {
	return Global ? Global->menuItems(place) : std::vector<MenuItem>();
}

void AddMessageMenu(not_null<Ui::PopupMenu*> menu, HistoryItem *item) {
	if (!item || item->history()->peer->isServiceUser()) {
		return;
	}
	const auto session = &item->history()->session();
	const auto itemId = item->fullId();
	for (const auto &entry : MenuItems(MenuPlace::Message)) {
		menu->addAction(entry.text, crl::guard(session, [=] {
			if (const auto item = session->data().message(itemId)) {
				ClickMenu(entry, session, item->history()->peer, item);
			}
		}), &st::menuIconBot);
	}
}

void ClickMenu(
		const MenuItem &item,
		not_null<Main::Session*> session,
		PeerData *peer,
		HistoryItem *message) {
	if (!Global) {
		return;
	}
	const auto account = AccountIndex(session);
	auto context = QJsonObject{ { u"account"_q, account } };
	if (peer) {
		context.insert(u"dialog_id"_q, qint64(DialogIdFromPeer(peer->id)));
		context.insert(u"peer"_q, PeerToJson(peer));
	}
	if (message) {
		context.insert(u"message"_q, MessageToJson(message, account));
	}
	Global->call(item.plugin, u"menu_click"_q, {
		{ u"callback"_q, item.callback },
		{ u"context"_q, context },
	});
}

bool InterceptSend(
		not_null<Main::Session*> session,
		Api::MessageToSend &message,
		std::optional<MsgId> localMessageId,
		Fn<void(bool)> &finished) {
	return Global && Global->interceptSend(
		session,
		message,
		localMessageId,
		finished);
}

bool InterceptRequest(
		not_null<MTP::Instance*> instance,
		int32 requestId,
		const MTP::details::SerializedRequest &request,
		Fn<void()> proceed) {
	return Global
		&& Global->interceptRequest(
			instance,
			requestId,
			request,
			std::move(proceed));
}

void ObserveResponse(
		not_null<MTP::Instance*> instance,
		const MTP::Response &response) {
	if (Global) {
		Global->observeResponse(instance, response);
	}
}

} // namespace AyuPlugins
