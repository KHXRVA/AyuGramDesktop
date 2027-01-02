// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/remote/remote_settings.h"

#include "apiwrap.h"
#include "ayu_build_config.h"
#include "base/platform/base_platform_info.h"
#include "base/timer.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "core/application.h"
#include "core/version.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "window/window_controller.h"

#include "styles/style_ayu_icons.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>

namespace YoruRemote {
namespace {

constexpr auto kPeriod = 60 * 60;
constexpr auto kRetryPeriod = 5 * 60;
constexpr auto kRequestedPeriod = 60;
constexpr auto kAnswerTimeout = 60;
constexpr auto kMaxFuture = 24 * 60 * 60;
constexpr auto kMaxHidden = 100;
constexpr auto kChannelIdShift = qint64(1000000000000);
constexpr auto kFirstTick = 5 * crl::time(1000);
constexpr auto kTick = 60 * crl::time(1000);

[[nodiscard]] QString DefaultBot() {
	return u"YoruHelp_bot"_q;
}

[[nodiscard]] QString StatePath() {
	return cWorkingDir() + u"tdata/yoru_remote.json"_q;
}

[[nodiscard]] QString System() {
	return Platform::IsWindows()
		? u"win"_q
		: Platform::IsLinux()
		? u"linux"_q
		: u"mac"_q;
}

[[nodiscard]] QString Local(const Text &text) {
	const auto russian = Lang::Id().startsWith(u"ru"_q);
	const auto &own = russian ? text.ru : text.en;
	return !own.isEmpty() ? own : russian ? text.en : text.ru;
}

[[nodiscard]] bool GoodName(const QString &name) {
	return !name.isEmpty()
		&& (name.size() <= 32)
		&& ranges::all_of(name, [](QChar ch) {
			return (ch >= 'a' && ch <= 'z')
				|| (ch >= 'A' && ch <= 'Z')
				|| (ch >= '0' && ch <= '9')
				|| (ch == '_');
		});
}

[[nodiscard]] ShownBadge Prepare(const Badge &badge) {
	const auto icons = [&]() -> std::pair<
			const style::icon*,
			const style::icon*> {
		if (badge.icon == u"heart"_q) {
			return { &st::yoruBadgeHeart, &st::yoruDialogsBadgeHeart };
		} else if (badge.icon == u"star"_q) {
			return { &st::yoruBadgeStar, &st::yoruDialogsBadgeStar };
		} else if (badge.icon == u"moon"_q) {
			return { &st::yoruBadgeMoon, &st::yoruDialogsBadgeMoon };
		} else if (badge.icon == u"bug"_q) {
			return { &st::yoruBadgeBug, &st::yoruDialogsBadgeBug };
		} else if (badge.icon == u"crown"_q) {
			return { &st::yoruBadgeCrown, &st::yoruDialogsBadgeCrown };
		}
		return { &st::yoruBadgeTorii, &st::yoruDialogsBadgeTorii };
	}();
	return {
		.profile = icons.first,
		.dialogs = icons.second,
		.color = QColor::fromRgb(QRgb(badge.color)),
		.text = badge.text,
	};
}

[[nodiscard]] QString MessageText(const MTPBotInlineResult &result) {
	const auto &message = result.match([](
			const auto &data) -> const MTPBotInlineMessage& {
		return data.vsend_message();
	});
	return message.match([](const MTPDbotInlineMessageText &data) {
		return qs(data.vmessage());
	}, [](const auto &) {
		return QString();
	});
}

class Loader final : public base::has_weak_ptr {
public:
	Loader();

	[[nodiscard]] rpl::producer<> changes() const {
		return _changes.events();
	}
	[[nodiscard]] const ShownBadge *badge(qint64 userId) const;
	[[nodiscard]] std::optional<ShownNews> news() const;
	void hideNews(const QString &key);
	[[nodiscard]] bool disabled(const QString &feature) const;
	[[nodiscard]] QString disabledText(const QString &feature) const;
	[[nodiscard]] bool known() const {
		return _settings.has_value();
	}
	[[nodiscard]] PluginTrust trust(const QString &hash) const;
	[[nodiscard]] QString blockedText(const QString &hash) const;
	[[nodiscard]] QString support() const;
	void askNow();

private:
	void load();
	void save();
	void apply(Settings &&settings);
	void refresh();
	void tick();
	[[nodiscard]] Main::Session *chooseSession() const;
	void ask(base::weak_ptr<Main::Session> session, int index);
	void ask(
		base::weak_ptr<Main::Session> session,
		int index,
		not_null<UserData*> bot);
	void next(base::weak_ptr<Main::Session> session, int index);
	[[nodiscard]] bool received(const MTPmessages_BotResults &result);
	[[nodiscard]] Place place() const;

	std::optional<Settings> _settings;
	QByteArray _body;
	qint64 _certificate = 0;
	std::vector<QString> _hidden;
	std::vector<ShownBadge> _badges;
	std::vector<QString> _bots;

	std::optional<ShownNews> _news;
	base::flat_map<QString, QString> _disabled;

	int _attempt = 0;
	TimeId _next = 0;
	TimeId _busyTill = 0;
	TimeId _asked = 0;
	base::Timer _timer;
	rpl::event_stream<> _changes;

};

Loader::Loader() : _timer([=] {
	_timer.callOnce(kTick);
	tick();
}) {
	load();
	refresh();
	_timer.callOnce(kFirstTick);
}

const ShownBadge *Loader::badge(qint64 userId) const {
	if (!_settings) {
		return nullptr;
	}
	const auto i = _settings->people.find(userId);
	return (i != end(_settings->people)) ? &_badges[i->second] : nullptr;
}

std::optional<ShownNews> Loader::news() const {
	return _news;
}

void Loader::hideNews(const QString &key) {
	if (ranges::contains(_hidden, key)) {
		return;
	}
	_hidden.push_back(key);
	if (_hidden.size() > kMaxHidden) {
		_hidden.erase(begin(_hidden));
	}
	save();
	refresh();
}

bool Loader::disabled(const QString &feature) const {
	return _disabled.contains(feature);
}

QString Loader::disabledText(const QString &feature) const {
	const auto i = _disabled.find(feature);
	return (i == end(_disabled))
		? QString()
		: i->second.isEmpty()
		? tr::ayu_RemoteDisabled(tr::now)
		: i->second;
}

PluginTrust Loader::trust(const QString &hash) const {
	return !_settings
		? PluginTrust::Unknown
		: _settings->blockedPlugins.contains(hash)
		? PluginTrust::Blocked
		: _settings->verifiedPlugins.contains(hash)
		? PluginTrust::Verified
		: PluginTrust::Unknown;
}

QString Loader::blockedText(const QString &hash) const {
	if (!_settings) {
		return QString();
	}
	const auto i = _settings->blockedPlugins.find(hash);
	return (i != end(_settings->blockedPlugins))
		? Local(i->second)
		: QString();
}

QString Loader::support() const {
	return (_settings && GoodName(_settings->support))
		? _settings->support
		: QString();
}

void Loader::load() {
	auto file = QFile(StatePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto object = QJsonDocument::fromJson(file.readAll()).object();
	_certificate = object.value(u"certificate"_q).toInteger();
	for (const auto &key : object.value(u"hidden"_q).toArray()) {
		_hidden.push_back(key.toString());
	}
	_body = QByteArray::fromBase64(
		object.value(u"body"_q).toString().toLatin1());
	if (auto settings = Parse(_body)) {
		apply(std::move(*settings));
	}
}

void Loader::save() {
	auto hidden = QJsonArray();
	for (const auto &key : _hidden) {
		hidden.push_back(key);
	}
	QDir().mkpath(cWorkingDir() + u"tdata"_q);
	auto file = QSaveFile(StatePath());
	if (!file.open(QIODevice::WriteOnly)) {
		return;
	}
	file.write(QJsonDocument(QJsonObject{
		{ u"certificate"_q, _certificate },
		{ u"hidden"_q, hidden },
		{ u"body"_q, QString::fromLatin1(_body.toBase64()) },
	}).toJson(QJsonDocument::Compact));
	file.commit();
}

void Loader::apply(Settings &&settings) {
	_settings = std::move(settings);
	_badges = _settings->badges
		| ranges::views::transform(Prepare)
		| ranges::to_vector;
}

Place Loader::place() const {
	auto result = Place{
		.system = System(),
		.build = qint64(AppVersion) * 100 + AYU_BUILD_REVISION,
		.now = base::unixtime::now(),
	};
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (const auto session = account->maybeSession()) {
			result.accounts.push_back(qint64(session->userId().bare));
		}
	}
	return result;
}

void Loader::refresh() {
	if (!_settings) {
		return;
	}
	const auto where = place();
	auto news = std::optional<ShownNews>();
	if (const auto found = FindNews(*_settings, where, _hidden)) {
		news = ShownNews{
			.key = NewsKey(*found),
			.title = Local(found->title),
			.text = Local(found->text),
			.url = found->url,
		};
	}
	auto disabled = base::flat_map<QString, QString>();
	for (const auto &off : _settings->switches) {
		if (const auto found = FindSwitch(*_settings, where, off.feature)) {
			disabled.emplace(off.feature, Local(found->text));
		}
	}
	const auto same = (_news.has_value() == news.has_value())
		&& (!news
			|| (news->key == _news->key
				&& news->title == _news->title
				&& news->text == _news->text
				&& news->url == _news->url))
		&& (_disabled == disabled);
	if (!same) {
		_news = std::move(news);
		_disabled = std::move(disabled);
		_changes.fire({});
	}
}

Main::Session *Loader::chooseSession() const {
	const auto good = [](Main::Session *session) {
		return session && !session->isTestMode();
	};
	const auto active = Core::App().domain().started()
		? Core::App().domain().active().maybeSession()
		: nullptr;
	if (good(active)) {
		return active;
	}
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (const auto session = account->maybeSession(); good(session)) {
			return session;
		}
	}
	return nullptr;
}

void Loader::tick() {
	refresh();
	const auto now = base::unixtime::now();
	if (now < _busyTill || (now < _next && _next <= now + kPeriod)) {
		return;
	}
	const auto window = Core::App().activePrimaryWindow();
	if (!window
		|| !window->widget()->isVisible()
		|| window->widget()->isMinimized()) {
		return;
	}
	const auto session = chooseSession();
	if (!session) {
		return;
	}
	_bots.clear();
	if (_settings) {
		for (const auto &name : _settings->bots) {
			if (GoodName(name) && !ranges::contains(_bots, name)) {
				_bots.push_back(name);
			}
		}
	}
	if (!ranges::contains(_bots, DefaultBot())) {
		_bots.push_back(DefaultBot());
	}
	_next = now + kRetryPeriod;
	_asked = now;
	++_attempt;
	ask(base::make_weak(session), 0);
}

void Loader::askNow() {
	const auto now = base::unixtime::now();
	if (now >= _asked && now < _asked + kRequestedPeriod) {
		return;
	}
	_next = 0;
	tick();
}

void Loader::ask(base::weak_ptr<Main::Session> weak, int index) {
	const auto session = weak.get();
	if (!session || index >= int(_bots.size())) {
		_busyTill = 0;
		return;
	}
	_busyTill = base::unixtime::now() + kAnswerTimeout;
	const auto name = _bots[index];
	const auto known = session->data().peerByUsername(name);
	if (const auto user = known ? known->asUser() : nullptr) {
		if (user->isBot()) {
			ask(weak, index, user);
			return;
		}
	}
	const auto attempt = _attempt;
	const auto failed = crl::guard(this, [=] {
		if (_attempt == attempt) {
			next(weak, index);
		}
	});
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(name),
		MTP_string()
	)).done(crl::guard(this, [=](const MTPcontacts_ResolvedPeer &result) {
		const auto strong = weak.get();
		if (!strong || _attempt != attempt) {
			return;
		}
		const auto &data = result.data();
		strong->data().processUsers(data.vusers());
		strong->data().processChats(data.vchats());
		const auto peer = strong->data().peerLoaded(
			peerFromMTP(data.vpeer()));
		const auto user = peer ? peer->asUser() : nullptr;
		if (user && user->isBot()) {
			ask(weak, index, user);
		} else {
			failed();
		}
	})).fail(failed).handleFloodErrors().send();
}

void Loader::ask(
		base::weak_ptr<Main::Session> weak,
		int index,
		not_null<UserData*> bot) {
	const auto attempt = _attempt;
	const auto failed = crl::guard(this, [=] {
		if (_attempt == attempt) {
			next(weak, index);
		}
	});
	bot->session().api().request(MTPmessages_GetInlineBotResults(
		MTP_flags(0),
		bot->inputUser(),
		bot->input(),
		MTPInputGeoPoint(),
		MTP_string(u"yoru1"_q),
		MTP_string()
	)).done(crl::guard(this, [=](const MTPmessages_BotResults &result) {
		if (_attempt != attempt) {
			return;
		} else if (received(result)) {
			_busyTill = 0;
			_next = base::unixtime::now() + kPeriod;
		} else {
			failed();
		}
	})).fail(failed).handleFloodErrors().send();
}

void Loader::next(base::weak_ptr<Main::Session> weak, int index) {
	ask(weak, index + 1);
}

bool Loader::received(const MTPmessages_BotResults &result) {
	auto texts = std::vector<QString>();
	for (const auto &item : result.data().vresults().v) {
		if (auto text = MessageText(item); !text.isEmpty()) {
			texts.push_back(std::move(text));
		}
	}
	const auto now = qint64(base::unixtime::now());
	const auto answer = Open(texts, ReleaseKey(), now, _certificate);
	auto settings = answer ? Parse(answer->body) : std::nullopt;
	if (!settings
		|| (settings->time > now + kMaxFuture)
		|| (_settings && settings->time < _settings->time)) {
		LOG(("Yoru Remote: the answer was refused, parts: %1."
			).arg(texts.size()));
		return false;
	}
	if (_body == answer->body && _certificate == answer->certificate) {
		return true;
	}
	_body = answer->body;
	_certificate = answer->certificate;
	apply(std::move(*settings));
	save();
	refresh();
	_changes.fire({});
	return true;
}

std::unique_ptr<Loader> Global;

} // namespace

void Start() {
	Global = std::make_unique<Loader>();
}

void Finish() {
	Global = nullptr;
}

rpl::producer<> Changes() {
	return Global ? Global->changes() : rpl::never<>();
}

const ShownBadge *FindBadge(not_null<PeerData*> peer) {
	if (!Global) {
		return nullptr;
	} else if (peer->isUser()) {
		return Global->badge(qint64(peerToUser(peer->id).bare));
	} else if (peer->isChannel()) {
		return Global->badge(
			-kChannelIdShift - qint64(peerToChannel(peer->id).bare));
	}
	return nullptr;
}

TextWithEntities BadgeText(const ShownBadge &badge, const QString &name) {
	return { Local(badge.text).replace(u"{name}"_q, name) };
}

std::optional<ShownNews> CurrentNews() {
	return Global ? Global->news() : std::nullopt;
}

void HideNews(const QString &key) {
	if (Global) {
		Global->hideNews(key);
	}
}

bool Disabled(const QString &feature) {
	return Global && Global->disabled(feature);
}

QString DisabledText(const QString &feature) {
	return Global ? Global->disabledText(feature) : QString();
}

void AskNow() {
	if (Global) {
		Global->askNow();
	}
}

bool Known() {
	return Global && Global->known();
}

PluginTrust TrustOfPlugin(const QString &hash) {
	return Global ? Global->trust(hash) : PluginTrust::Unknown;
}

QString BlockedPluginText(const QString &hash) {
	return Global ? Global->blockedText(hash) : QString();
}

QString SupportName() {
	const auto name = Global ? Global->support() : QString();
	return name.isEmpty() ? DefaultBot() : name;
}

QString SupportLink(const QString &action) {
	const auto name = Global ? Global->support() : QString();
	return name.isEmpty()
		? QString()
		: u"https://t.me/%1?start=%2_%3"_q.arg(name, action, System());
}

} // namespace YoruRemote
