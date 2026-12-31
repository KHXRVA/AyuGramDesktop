// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/plugins/plugin_host.h"

#include "ayu/features/plugins/plugin_runtime.h"
#include "base/timer.h"
#include "logs.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>

#ifdef Q_OS_WIN
#include "base/platform/base_platform_info.h"

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <userenv.h>
#endif // Q_OS_WIN

namespace AyuPlugins {
namespace {

constexpr auto kMaxLine = 32 * 1024 * 1024;
constexpr auto kMaxTimeouts = 3;
constexpr auto kStopTimeout = crl::time(2000);

#ifdef Q_OS_WIN

constexpr auto kMemoryLimit = SIZE_T(1024) * 1024 * 1024;

struct SidDeleter {
	void operator()(void *sid) const {
		LocalFree(sid);
	}
};
using SidPointer = std::unique_ptr<void, SidDeleter>;

struct ContainerApi {
	decltype(&CreateAppContainerProfile) create = nullptr;
	decltype(&DeleteAppContainerProfile) remove = nullptr;
	decltype(&DeriveAppContainerSidFromAppContainerName) derive = nullptr;

	explicit operator bool() const {
		return create && remove && derive;
	}
};

[[nodiscard]] const ContainerApi &Api() {
	static const auto result = [] {
		auto api = ContainerApi();
		if (const auto module = LoadLibraryExW(
				L"userenv.dll",
				nullptr,
				LOAD_LIBRARY_SEARCH_SYSTEM32)) {
			const auto load = [&](auto &method, const char *name) {
				method = reinterpret_cast<std::decay_t<decltype(method)>>(
					GetProcAddress(module, name));
			};
			load(api.create, "CreateAppContainerProfile");
			load(api.remove, "DeleteAppContainerProfile");
			load(api.derive, "DeriveAppContainerSidFromAppContainerName");
		}
		return api;
	}();
	return result;
}

[[nodiscard]] std::wstring ContainerName(const QString &key) {
	const auto hash = QCryptographicHash::hash(
		(QDir(RootPath()).absolutePath() + '|' + key).toUtf8(),
		QCryptographicHash::Sha256).toHex().left(24);
	return (u"Yoru.Plugin."_q + QString::fromLatin1(hash)).toStdWString();
}

[[nodiscard]] SidPointer SidFromString(const wchar_t *text) {
	auto sid = PSID();
	return ConvertStringSidToSidW(text, &sid)
		? SidPointer(sid)
		: SidPointer();
}

void RemoveContainers(PACL list) {
	const auto authority = SID_IDENTIFIER_AUTHORITY(
		SECURITY_APP_PACKAGE_AUTHORITY);
	for (auto i = list ? int(list->AceCount) : 0; i-- > 0;) {
		auto raw = LPVOID();
		if (!GetAce(list, i, &raw)) {
			continue;
		}
		const auto header = static_cast<ACE_HEADER*>(raw);
		if (header->AceType != ACCESS_ALLOWED_ACE_TYPE) {
			continue;
		}
		const auto sid = PSID(
			&reinterpret_cast<ACCESS_ALLOWED_ACE*>(raw)->SidStart);
		if (!memcmp(
				GetSidIdentifierAuthority(sid),
				&authority,
				sizeof(authority))
			&& *GetSidSubAuthorityCount(sid) > 2
			&& *GetSidSubAuthority(sid, 0) == SECURITY_APP_PACKAGE_BASE_RID) {
			DeleteAce(list, i);
		}
	}
}

[[nodiscard]] bool Grant(
		const QString &path,
		PSID sid,
		DWORD mask,
		bool exclusive = false) {
	auto native = QDir::toNativeSeparators(
		QDir(path).absolutePath()).toStdWString();
	auto was = PACL();
	auto now = PACL();
	auto descriptor = PSECURITY_DESCRIPTOR();
	if (GetNamedSecurityInfoW(
			native.c_str(),
			SE_FILE_OBJECT,
			DACL_SECURITY_INFORMATION,
			nullptr,
			nullptr,
			&was,
			nullptr,
			&descriptor) != ERROR_SUCCESS) {
		return false;
	}
	if (exclusive) {
		RemoveContainers(was);
	}
	auto access = EXPLICIT_ACCESSW();
	access.grfAccessPermissions = mask;
	access.grfAccessMode = SET_ACCESS;
	access.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
	access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
	access.Trustee.ptstrName = static_cast<LPWSTR>(sid);
	auto result = SetEntriesInAclW(1, &access, was, &now);
	if (result == ERROR_SUCCESS) {
		result = SetNamedSecurityInfoW(
			native.data(),
			SE_FILE_OBJECT,
			DACL_SECURITY_INFORMATION,
			nullptr,
			nullptr,
			now,
			nullptr);
		LocalFree(now);
	}
	LocalFree(descriptor);
	return (result == ERROR_SUCCESS);
}

[[nodiscard]] HANDLE CreateLimitedJob() {
	const auto job = CreateJobObjectW(nullptr, nullptr);
	if (!job) {
		return nullptr;
	}
	auto limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION();
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
		| JOB_OBJECT_LIMIT_ACTIVE_PROCESS
		| JOB_OBJECT_LIMIT_PROCESS_MEMORY
		| JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
	limits.BasicLimitInformation.ActiveProcessLimit = 1;
	limits.ProcessMemoryLimit = kMemoryLimit;
	auto ui = JOBOBJECT_BASIC_UI_RESTRICTIONS();
	ui.UIRestrictionsClass = JOB_OBJECT_UILIMIT_DESKTOP
		| JOB_OBJECT_UILIMIT_DISPLAYSETTINGS
		| JOB_OBJECT_UILIMIT_EXITWINDOWS
		| JOB_OBJECT_UILIMIT_GLOBALATOMS
		| JOB_OBJECT_UILIMIT_HANDLES
		| JOB_OBJECT_UILIMIT_READCLIPBOARD
		| JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS
		| JOB_OBJECT_UILIMIT_WRITECLIPBOARD;
	if (!SetInformationJobObject(
			job,
			JobObjectExtendedLimitInformation,
			&limits,
			sizeof(limits))
		|| !SetInformationJobObject(
			job,
			JobObjectBasicUIRestrictions,
			&ui,
			sizeof(ui))) {
		CloseHandle(job);
		return nullptr;
	}
	return job;
}

#endif // Q_OS_WIN

} // namespace

struct Host::Sandbox {
#ifdef Q_OS_WIN
	SidPointer internet;
	SID_AND_ATTRIBUTES capability = {};
	PSID container = nullptr;
	SECURITY_CAPABILITIES capabilities = {};
	DWORD childPolicy = PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
	HANDLE job = nullptr;
	std::vector<char> memory;
	LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;
	STARTUPINFOEXW startup = {};

	~Sandbox() {
		if (list) {
			DeleteProcThreadAttributeList(list);
		}
		if (container) {
			FreeSid(container);
		}
		if (job) {
			CloseHandle(job);
		}
	}
#endif // Q_OS_WIN
};

bool SandboxSupported() {
#ifdef Q_OS_WIN
	return Platform::IsWindows10OrGreater() && bool(Api());
#elif defined Q_OS_LINUX // Q_OS_WIN
	return !QStandardPaths::findExecutable(u"bwrap"_q).isEmpty()
		&& !QStandardPaths::findExecutable(u"python3"_q).isEmpty();
#else // Q_OS_WIN || Q_OS_LINUX
	return false;
#endif // Q_OS_WIN || Q_OS_LINUX
}

void ForgetSandbox(const QString &key) {
#ifdef Q_OS_WIN
	if (SandboxSupported()) {
		Api().remove(ContainerName(key).c_str());
	}
#endif // Q_OS_WIN
}

Host::Host(
	HostConfig config,
	Command command,
	Ask ask,
	Died died)
: _config(std::move(config))
, _command(std::move(command))
, _ask(std::move(ask))
, _died(std::move(died)) {
	connect(&_process, &QProcess::readyReadStandardOutput, this, [=] {
		read();
	});
	connect(&_process, &QProcess::readyReadStandardError, this, [=] {
		const auto text = QString::fromUtf8(
			_process.readAllStandardError()).trimmed();
		if (!text.isEmpty()) {
			LOG(("Plugin %1: %2").arg(_config.key, text.left(4000)));
		}
	});
	connect(&_process, &QProcess::finished, this, [=] {
		finished();
	});
}

Host::~Host() {
	_stopping = true;
	_process.disconnect(this);
	if (_process.state() != QProcess::NotRunning) {
		_process.kill();
		_process.waitForFinished(500);
	}
}

bool Host::start() {
	if (!SandboxSupported() || !QDir().mkpath(_config.workPath)) {
		return false;
	}
	_sandbox = std::make_unique<Sandbox>();
	if (!prepareSandbox()) {
		LOG(("Plugin Error: could not prepare sandbox for %1."
			).arg(_config.key));
		return false;
	}
	_process.start();
	if (!_process.waitForStarted(5000)) {
		LOG(("Plugin Error: could not start %1, %2."
			).arg(_config.key, _process.errorString()));
		return false;
	}
	return true;
}

bool Host::prepareSandbox() {
	const auto host = QDir(SdkPath()).absoluteFilePath(u"host.py"_q);
	const auto data = QDir(_config.workPath).absolutePath();
	auto environment = QProcessEnvironment();
#ifdef Q_OS_WIN
	const auto system = QProcessEnvironment::systemEnvironment();
	for (const auto &name : { u"SystemRoot"_q, u"SystemDrive"_q }) {
		environment.insert(name, system.value(name));
	}
	for (const auto &name : {
			u"LOCALAPPDATA"_q,
			u"APPDATA"_q,
			u"USERPROFILE"_q,
			u"TEMP"_q,
			u"TMP"_q }) {
		environment.insert(name, QDir::toNativeSeparators(data));
	}
	_process.setProcessEnvironment(environment);
	_process.setWorkingDirectory(data);
	_process.setProgram(PythonPath());
	_process.setArguments({ u"-I"_q, u"-B"_q, u"-X"_q, u"utf8"_q, host });

	const auto raw = _sandbox.get();
	const auto name = ContainerName(_config.key);
	if (FAILED(Api().create(
			name.c_str(),
			name.c_str(),
			L"Yoru plugin",
			nullptr,
			0,
			&raw->container))
		&& FAILED(Api().derive(name.c_str(), &raw->container))) {
		return false;
	}
	const auto packages = SidFromString(L"S-1-15-2-1");
	raw->internet = SidFromString(L"S-1-15-3-1");
	if (!packages
		|| !raw->internet
		|| !Grant(
			RuntimePath(),
			packages.get(),
			GENERIC_READ | GENERIC_EXECUTE)
		|| !Grant(data, raw->container, GENERIC_ALL, true)
		|| !ranges::all_of(_config.paths, [&](const QString &path) {
			return allow(path);
		})) {
		return false;
	}
	raw->job = CreateLimitedJob();
	if (!raw->job) {
		return false;
	}
	raw->capability = { raw->internet.get(), SE_GROUP_ENABLED };
	raw->capabilities.AppContainerSid = raw->container;
	if (_config.network) {
		raw->capabilities.Capabilities = &raw->capability;
		raw->capabilities.CapabilityCount = 1;
	}
	constexpr auto kAttributes = 3;
	auto size = SIZE_T();
	InitializeProcThreadAttributeList(nullptr, kAttributes, 0, &size);
	raw->memory.resize(size);
	const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
		raw->memory.data());
	if (!InitializeProcThreadAttributeList(list, kAttributes, 0, &size)) {
		return false;
	}
	raw->list = list;
	const auto set = [&](DWORD_PTR attribute, void *value, SIZE_T bytes) {
		return UpdateProcThreadAttribute(
			list,
			0,
			attribute,
			value,
			bytes,
			nullptr,
			nullptr);
	};
	if (!set(
			PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
			&raw->capabilities,
			sizeof(raw->capabilities))
		|| !set(
			PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY,
			&raw->childPolicy,
			sizeof(raw->childPolicy))
		|| !set(
			PROC_THREAD_ATTRIBUTE_JOB_LIST,
			&raw->job,
			sizeof(raw->job))) {
		return false;
	}
	_process.setCreateProcessArgumentsModifier([=](
			QProcess::CreateProcessArguments *args) {
		raw->startup.StartupInfo = *reinterpret_cast<STARTUPINFOW*>(
			args->startupInfo);
		raw->startup.StartupInfo.cb = sizeof(raw->startup);
		raw->startup.lpAttributeList = raw->list;
		args->startupInfo = reinterpret_cast<Q_STARTUPINFO*>(&raw->startup);
		args->flags &= ~DWORD(CREATE_NO_WINDOW | CREATE_NEW_CONSOLE);
		args->flags |= EXTENDED_STARTUPINFO_PRESENT
			| DETACHED_PROCESS
			| BELOW_NORMAL_PRIORITY_CLASS;
	});
	return true;
#elif defined Q_OS_LINUX // Q_OS_WIN
	environment.insert(u"PATH"_q, u"/usr/bin:/bin"_q);
	environment.insert(u"LANG"_q, u"C.UTF-8"_q);
	environment.insert(u"HOME"_q, data);
	_process.setProcessEnvironment(environment);
	auto arguments = QStringList{
		u"--unshare-all"_q,
		u"--die-with-parent"_q,
		u"--new-session"_q,
		u"--cap-drop"_q, u"ALL"_q,
		u"--proc"_q, u"/proc"_q,
		u"--dev"_q, u"/dev"_q,
		u"--tmpfs"_q, u"/tmp"_q,
		u"--ro-bind"_q, u"/usr"_q, u"/usr"_q,
	};
	for (const auto &path : { u"/bin"_q, u"/lib"_q, u"/lib64"_q }) {
		const auto info = QFileInfo(path);
		if (info.isSymLink()) {
			arguments << u"--symlink"_q
				<< (u"usr"_q + path)
				<< path;
		} else if (info.exists()) {
			arguments << u"--ro-bind"_q << path << path;
		}
	}
	if (_config.network) {
		arguments << u"--share-net"_q;
		for (const auto &path : {
				u"/etc/resolv.conf"_q,
				u"/etc/ssl"_q,
				u"/etc/pki"_q,
				u"/etc/ca-certificates"_q,
				u"/etc/hosts"_q,
				u"/etc/nsswitch.conf"_q }) {
			arguments << u"--ro-bind-try"_q << path << path;
		}
	}
	const auto runtime = QDir(RuntimePath()).absolutePath();
	arguments << u"--ro-bind"_q << runtime << runtime
		<< u"--bind"_q << data << data;
	for (const auto &path : _config.paths) {
		const auto folder = QDir(path).absolutePath();
		if (!QDir().mkpath(folder)) {
			return false;
		}
		arguments << u"--bind"_q << folder << folder;
	}
	arguments << u"--chdir"_q << data
		<< PythonPath()
		<< u"-I"_q << u"-B"_q << u"-X"_q << u"utf8"_q << host;
	_process.setProgram(QStandardPaths::findExecutable(u"bwrap"_q));
	_process.setArguments(arguments);
	return true;
#else // Q_OS_WIN || Q_OS_LINUX
	return false;
#endif // Q_OS_WIN || Q_OS_LINUX
}

bool Host::allow(const QString &path) {
#ifdef Q_OS_WIN
	return QDir().mkpath(path)
		&& Grant(path, _sandbox->container, GENERIC_ALL, true);
#else // Q_OS_WIN
	return _config.paths.contains(path);
#endif // Q_OS_WIN
}

void Host::stop() {
	if (_stopping) {
		return;
	}
	_stopping = true;
	_process.closeWriteChannel();
	QTimer::singleShot(kStopTimeout, &_process, [=] {
		_process.kill();
	});
}

void Host::wait(crl::time timeout) {
	if (_process.state() != QProcess::NotRunning) {
		_process.waitForFinished(int(timeout));
	}
}

void Host::call(
		const QString &plugin,
		const QString &method,
		const QJsonObject &args,
		Reply reply,
		crl::time timeout) {
	if (_stopping || _process.state() == QProcess::NotRunning) {
		if (reply) {
			reply({}, u"stopped"_q);
		}
		return;
	}
	auto object = QJsonObject{
		{ u"t"_q, u"call"_q },
		{ u"m"_q, method },
		{ u"a"_q, args },
	};
	if (!plugin.isEmpty()) {
		object.insert(u"p"_q, plugin);
	}
	const auto id = ++_lastId;
	object.insert(u"id"_q, id);
	_waiting.emplace(id, Waiting{
		.plugin = plugin,
		.reply = std::move(reply),
	});
	QTimer::singleShot(timeout, this, [=] {
		timedOut(id);
	});
	write(object);
}

void Host::write(const QJsonObject &object) {
	_process.write(
		QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
}

void Host::read() {
	_buffer += _process.readAllStandardOutput();
	if (_buffer.size() > kMaxLine) {
		_buffer.clear();
		_process.kill();
		return;
	}
	const auto guard = QPointer<Host>(this);
	auto from = 0;
	while (true) {
		const auto till = _buffer.indexOf('\n', from);
		if (till < 0) {
			break;
		}
		const auto line = _buffer.mid(from, till - from);
		from = till + 1;
		handle(line);
		if (!guard) {
			return;
		}
	}
	_buffer.remove(0, from);
}

void Host::handle(const QByteArray &line) {
	const auto object = QJsonDocument::fromJson(line).object();
	const auto type = object.value(u"t"_q).toString();
	const auto method = object.value(u"m"_q).toString();
	const auto args = object.value(u"a"_q).toObject();
	const auto plugin = object.value(u"p"_q).toString();
	if (type == u"cmd"_q) {
		if (!_stopping || method == u"log"_q) {
			_command(plugin, method, args);
		}
	} else if (type == u"ask"_q) {
		const auto id = object.value(u"id"_q);
		_ask(plugin, method, args, crl::guard(this, [=](
				const QJsonValue &result,
				const QString &error) {
			if (_process.state() != QProcess::Running) {
				return;
			}
			write({
				{ u"t"_q, u"ret"_q },
				{ u"id"_q, id },
				{ u"p"_q, plugin },
				{ u"r"_q, result },
				{ u"e"_q, error.isEmpty() ? QJsonValue() : error },
			});
		}));
	} else if (type == u"ret"_q) {
		const auto i = _waiting.find(object.value(u"id"_q).toInt());
		if (i == end(_waiting)) {
			return;
		}
		_timeouts.remove(i->second.plugin);
		const auto reply = std::move(i->second.reply);
		_waiting.erase(i);
		if (reply) {
			reply(object.value(u"r"_q), object.value(u"e"_q).toString());
		}
	}
}

void Host::timedOut(int id) {
	const auto i = _waiting.find(id);
	if (i == end(_waiting)) {
		return;
	}
	const auto plugin = i->second.plugin;
	const auto reply = std::move(i->second.reply);
	_waiting.erase(i);
	const auto guard = QPointer<Host>(this);
	if (reply) {
		reply({}, u"timeout"_q);
	}
	if (guard && ++_timeouts[plugin] >= kMaxTimeouts && !_stopping) {
		_stopping = true;
		_process.disconnect(this);
		_process.kill();
		_died(u"hang"_q, { plugin });
	}
}

void Host::finished() {
	const auto stopping = std::exchange(_stopping, true);
	if (!stopping) {
		LOG(("Plugin Error: process %1 finished with code %2."
			).arg(_config.key
			).arg(_process.exitCode()));
	}
	const auto guard = QPointer<Host>(this);
	auto suspects = QStringList();
	for (auto &[id, waiting] : base::take(_waiting)) {
		if (!waiting.plugin.isEmpty()
			&& !suspects.contains(waiting.plugin)) {
			suspects.push_back(waiting.plugin);
		}
		if (waiting.reply) {
			waiting.reply({}, u"stopped"_q);
			if (!guard) {
				return;
			}
		}
	}
	if (!stopping) {
		_died(u"crash"_q, suspects);
	}
}

} // namespace AyuPlugins
