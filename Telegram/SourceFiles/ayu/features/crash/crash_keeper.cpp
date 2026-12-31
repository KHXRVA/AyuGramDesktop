// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/crash/crash_keeper.h"

#include "api/api_common.h"
#include "apiwrap.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/remote/remote_settings.h"
#include "ayu_build_config.h"
#include "base/platform/base_platform_info.h"
#include "base/zlib_help.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "core/version.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "ui/boxes/confirm_box.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/toast/toast.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSysInfo>
#include <QtCore/QTimer>

namespace YoruCrash {
namespace {

constexpr auto kKeepReports = 10;
constexpr auto kLogTail = 256 * 1024;
constexpr auto kMaxDump = 20 * 1024 * 1024;
constexpr auto kStartSeconds = 30;
constexpr auto kStartCrashes = 2;
constexpr auto kOfferDelay = crl::time(4000);
constexpr auto kOfferAttempts = 60;

bool Crashed = false;
int StartCrashes = 0;
QString LastReport;

[[nodiscard]] QString Folder() {
	return cWorkingDir() + u"tdata/dumps/"_q;
}

[[nodiscard]] QString CounterPath() {
	return Folder() + u"start_crashes"_q;
}

[[nodiscard]] QByteArray ReadTail(const QString &path, qint64 limit) {
	auto file = QFile(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return QByteArray();
	}
	if (file.size() > limit) {
		file.seek(file.size() - limit);
	}
	return file.readAll();
}

[[nodiscard]] QString Field(const QByteArray &report, const QString &name) {
	const auto expression = QRegularExpression(
		u"^"_q + QRegularExpression::escape(name) + u":\\s*(.+?)\\s*$"_q,
		QRegularExpression::MultilineOption);
	return expression.match(QString::fromUtf8(report)).captured(1);
}

[[nodiscard]] QByteArray HidePersonal(const QByteArray &content) {
	const auto home = QDir::homePath();
	auto text = QString::fromUtf8(content);
	for (const auto &path : { home, QDir::toNativeSeparators(home) }) {
		if (path.size() > 3) {
			text.replace(path, u"<home>"_q, Qt::CaseInsensitive);
		}
	}
	for (const auto &name : {
			QSysInfo::machineHostName(),
			QFileInfo(home).fileName() }) {
		if (name.size() > 2) {
			text.replace(name, u"<name>"_q, Qt::CaseInsensitive);
		}
	}
	return text.toUtf8();
}

[[nodiscard]] QString FindDump(const QByteArray &report) {
	auto name = Field(report, u"Minidump"_q);
	if (name.isEmpty()) {
		return QString();
	}
	name = QFileInfo(name).fileName();
	if (!name.endsWith(u".dmp"_q)) {
		name += u".dmp"_q;
	}
	const auto path = Folder() + name;
	return QFile::exists(path) ? path : QString();
}

void AddFile(
		zlib::FileToWrite &zip,
		const char *name,
		const QByteArray &content) {
	auto info = zip_fileinfo{ { 0, 0, 0, 0, 0, 0 }, 0, 0, 0 };
	zip.openNewFile(
		name,
		&info,
		nullptr,
		0,
		nullptr,
		0,
		nullptr,
		Z_DEFLATED,
		Z_DEFAULT_COMPRESSION);
	zip.writeInFile(content.constData(), content.size());
	zip.closeFile();
}

void CountStartCrashes(const QByteArray &report, const QDateTime &when) {
	const auto launched = QDateTime::fromString(
		Field(report, u"Launched"_q),
		u"dd.MM.yyyy hh:mm:ss"_q);
	const auto quick = !report.isEmpty()
		&& launched.isValid()
		&& (launched.secsTo(when) < kStartSeconds);
	StartCrashes = quick ? (ReadTail(CounterPath(), 16).toInt() + 1) : 0;
	if (!quick) {
		QFile::remove(CounterPath());
		return;
	}
	auto file = QFile(CounterPath());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QByteArray::number(StartCrashes));
	}
}

void RemoveOldReports() {
	const auto list = QDir(Folder()).entryInfoList(
		{ u"yoru-crash-*.zip"_q, u"yoru-closed-*.zip"_q },
		QDir::Files,
		QDir::Time);
	for (auto i = kKeepReports; i < int(list.size()); ++i) {
		QFile::remove(list[i].absoluteFilePath());
	}
}

[[nodiscard]] QString Version() {
	return u"%1 r%2"_q
		.arg(QString::fromLatin1(AppVersionStr))
		.arg(AYU_BUILD_REVISION);
}

void SendTo(not_null<UserData*> bot, const QString &path) {
	const auto session = &bot->session();
	auto list = Storage::PrepareMediaList(
		QStringList{ path },
		st::sendMediaPreviewSize,
		session->premium());
	if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
		OpenFolder();
		return;
	}
	list.files.front().caption = TextWithTags{
		u"#crash Yoru %1, %2"_q.arg(
			Version(),
			Platform::IsWindows()
				? u"Windows"_q
				: Platform::IsLinux()
				? u"Linux"_q
				: u"macOS"_q),
	};
	auto action = Api::SendAction(session->data().history(bot));
	action.clearDraft = false;
	session->api().sendFiles(
		std::move(list),
		SendMediaType::File,
		nullptr,
		action);
	if (const auto window = Core::App().windowFor(
			not_null<PeerData*>(bot))) {
		if (const auto controller = window->sessionController()) {
			controller->showPeerHistory(bot);
		}
	}
	Ui::Toast::Show(tr::ayu_CrashSent(tr::now));
}

void Send(not_null<Window::SessionController*> controller) {
	const auto path = LastReport;
	const auto session = &controller->session();
	const auto name = YoruRemote::SupportName();
	const auto fail = [=] {
		OpenFolder();
		Ui::Toast::Show(tr::ayu_CrashSendFailed(tr::now));
	};
	const auto known = session->data().peerByUsername(name);
	if (const auto user = known ? known->asUser() : nullptr) {
		if (user->isBot()) {
			SendTo(user, path);
			return;
		}
	}
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(name),
		MTP_string()
	)).done(crl::guard(controller, [=](
			const MTPcontacts_ResolvedPeer &result) {
		const auto &data = result.data();
		session->data().processUsers(data.vusers());
		session->data().processChats(data.vchats());
		const auto peer = session->data().peerLoaded(
			peerFromMTP(data.vpeer()));
		const auto user = peer ? peer->asUser() : nullptr;
		if (user && user->isBot()) {
			SendTo(user, path);
		} else {
			fail();
		}
	})).fail(crl::guard(controller, fail)).send();
}

void Offer(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	auto box = Ui::MakeConfirmBox({
		.text = tr::ayu_CrashOffer(
			tr::now,
			lt_bot,
			'@' + YoruRemote::SupportName()),
		.confirmed = [=](Fn<void()> close) {
			close();
			if (const auto strong = weak.get()) {
				Send(strong);
			}
		},
		.confirmText = tr::ayu_CrashOfferSend(),
		.cancelText = tr::ayu_CrashOfferSkip(),
		.title = tr::ayu_CrashOfferTitle(),
	});
	controller->show(std::move(box));
}

void TryOffer(int left) {
	if (Core::Quitting() || left <= 0) {
		return;
	}
	const auto window = Core::App().activePrimaryWindow();
	const auto controller = window ? window->sessionController() : nullptr;
	if (controller && window->widget()->isVisible()) {
		Offer(controller);
		return;
	}
	QTimer::singleShot(kOfferDelay, qApp, [=] { TryOffer(left - 1); });
}

} // namespace

QString PreviousLogPath() {
	return Folder() + u"previous_log.txt"_q;
}

void Keep(const QByteArray &report) {
	QDir().mkpath(Folder());
	const auto when = QFileInfo(
		cWorkingDir() + u"tdata/working"_q).lastModified();
	Crashed = !report.isEmpty();
	CountStartCrashes(report, when);

	const auto dump = FindDump(report);
	auto zip = zlib::FileToWrite();
	AddFile(zip, "report.txt", HidePersonal(Crashed
		? report
		: QByteArray("The client was closed without a crash report.\n")));
	if (!dump.isEmpty() && QFileInfo(dump).size() < kMaxDump) {
		AddFile(zip, "crash.dmp", ReadTail(dump, kMaxDump));
	}
	AddFile(zip, "log.txt", HidePersonal(
		ReadTail(PreviousLogPath(), kLogTail)));
	zip.close();
	if (zip.error() != ZIP_OK) {
		LOG(("Crash Error: could not pack the report."));
		return;
	}
	const auto path = Folder()
		+ (Crashed ? u"yoru-crash-"_q : u"yoru-closed-"_q)
		+ QDateTime::currentDateTime().toString(u"yyyyMMdd-hhmmss"_q)
		+ u".zip"_q;
	auto file = QFile(path);
	const auto content = zip.result();
	if (!file.open(QIODevice::WriteOnly)
		|| file.write(content) != content.size()) {
		LOG(("Crash Error: could not save the report."));
		return;
	}
	file.close();
	if (!dump.isEmpty()) {
		QFile::remove(dump);
	}
	if (Crashed) {
		LastReport = path;
	}
	RemoveOldReports();
	LOG(("Crash: the report is saved, %1.").arg(QFileInfo(path).fileName()));
}

bool CrashedLastTime() {
	return Crashed;
}

bool CrashesAtStart() {
	return StartCrashes >= kStartCrashes;
}

void OfferLater() {
	if (LastReport.isEmpty()
		|| !AyuSettings::getInstance().crashReporting()) {
		return;
	}
	QTimer::singleShot(kOfferDelay, qApp, [] { TryOffer(kOfferAttempts); });
}

void OpenFolder() {
	if (!LastReport.isEmpty()) {
		File::ShowInFolder(LastReport);
	}
}

} // namespace YoruCrash
