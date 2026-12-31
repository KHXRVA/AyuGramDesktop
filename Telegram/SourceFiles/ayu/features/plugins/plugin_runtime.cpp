// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/plugins/plugin_runtime.h"

#include "base/zlib_help.h"
#include "core/version.h"
#include "logs.h"
#include "settings.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QStandardPaths>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace AyuPlugins {
namespace {

constexpr auto kRuntimeVersion = "3.11.9-2";
constexpr auto kMaxUnpackedFile = 64 * 1024 * 1024;
constexpr auto kTransferTimeout = 30 * 1000;

struct Package {
	const char *url = nullptr;
	const char *hash = nullptr;
	int64 size = 0;
	bool library = true;
};

const auto kPackages = std::vector<Package>{
#ifdef Q_OS_WIN
	{
		"https://www.python.org/ftp/python/3.11.9/python-3.11.9-embed-amd64.zip",
		"009d6bf7e3b2ddca3d784fa09f90fe54336d5b60f0e0f305c37f400bf83cfd3b",
		11249023,
		false,
	},
	{
		"https://files.pythonhosted.org/packages/50/92/529dd4a3af41874d0cac3c495ec9622c1457cbe7b8276fa8b767235ab8d2/charset_normalizer-3.5.3-cp311-cp311-win_amd64.whl",
		"cd5422fd4f8a7859846c9289e310dd95c0d1890c31819667942753e510f88f69",
		212879,
	},
#else // Q_OS_WIN
	{
		"https://files.pythonhosted.org/packages/d2/0d/07ab8eb9b7015274353eac2add4067bde1ab1b51912bbae505392905eedd/charset_normalizer-3.5.3-py3-none-any.whl",
		"96e268b0cbda016ac519513294fcd17032264085b600abaac58b93049477e132",
		68878,
	},
#endif // Q_OS_WIN
	{
		"https://files.pythonhosted.org/packages/6d/39/5eec3296860b94ac20bb8ed807725b88f6adfab3f343df592afd975f5f86/certifi-2026.11.20-py3-none-any.whl",
		"7422df25243767b9877031a2248cb14d09ddac9beee846f4cef3d5c9191d488f",
		127913,
	},
	{
		"https://files.pythonhosted.org/packages/30/a7/caf58945e4b58d65a2e1600a58874c054186ed409c4ea39de423a0862dcb/idna-3.22-py3-none-any.whl",
		"31a31af1332d71003834bba75d6ace36b5c68932a27e803d745d3fb0e78988e4",
		70668,
	},
	{
		"https://files.pythonhosted.org/packages/a0/f4/c67b0b3f1b9245e8d266f0f112c500d50e5b4e83cb6f3b71b6528104182a/requests-2.34.2-py3-none-any.whl",
		"2a0d60c172f83ac6ab31e4554906c0f3b3588d37b5cb939b1c061f4907e278e0",
		73075,
	},
	{
		"https://files.pythonhosted.org/packages/2a/6c/4df62db7d535c9b55abf7dfc92f86f15234eb82f7f45ce9ffc2be9f70743/urllib3-2.8.1-py3-none-any.whl",
		"12e17a1ecf5a4b92c85b50e43c624b039033bf0ffadb98f77cd8e53fa57b0435",
		137362,
	},
};

[[nodiscard]] QString VersionFile() {
	return RuntimePath() + u"version.txt"_q;
}

[[nodiscard]] bool WriteFile(const QString &path, const QByteArray &content) {
	if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
		return false;
	}
	auto file = QFile(path);
	return file.open(QIODevice::WriteOnly)
		&& (file.write(content) == content.size());
}

[[nodiscard]] QByteArray ReadFile(const QString &path) {
	auto file = QFile(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[nodiscard]] bool Unpack(const QByteArray &archive, const QString &folder) {
	auto zip = zlib::FileToRead(archive);
	if (zip.goToFirstFile() != UNZ_OK) {
		return false;
	}
	while (true) {
		const auto name = zip.getCurrentFileName();
		if (zip.error() != UNZ_OK
			|| name.isEmpty()
			|| name.startsWith('/')
			|| name.contains(':')
			|| name.contains('\\')
			|| name.split('/').contains(u".."_q)) {
			return false;
		}
		if (!name.endsWith('/')) {
			const auto content = zip.readCurrentFileContent(kMaxUnpackedFile);
			if (zip.error() != UNZ_OK
				|| !WriteFile(folder + name, content)) {
				return false;
			}
		}
		const auto next = zip.goToNextFile();
		if (next == UNZ_END_OF_LIST_OF_FILE) {
			return true;
		} else if (next != UNZ_OK) {
			return false;
		}
	}
}

class Download final : public QObject {
public:
	Download(
		Fn<void(int64 ready, int64 total)> progress,
		Fn<void(const QString &error)> done);

	void subscribe(
		Fn<void(int64 ready, int64 total)> progress,
		Fn<void(const QString &error)> done);

private:
	void next();
	void received();
	void finish(const QString &error);

	QNetworkAccessManager _manager;
	QNetworkReply *_reply = nullptr;
	std::vector<Fn<void(int64 ready, int64 total)>> _progress;
	std::vector<Fn<void(const QString &error)>> _done;
	QString _folder;
	int _index = 0;
	int64 _ready = 0;

};

QPointer<Download> Active;

Download::Download(
	Fn<void(int64 ready, int64 total)> progress,
	Fn<void(const QString &error)> done)
: _folder(RootPath() + u"runtime_new/"_q) {
	subscribe(std::move(progress), std::move(done));
	QDir(_folder).removeRecursively();
	next();
}

void Download::subscribe(
		Fn<void(int64 ready, int64 total)> progress,
		Fn<void(const QString &error)> done) {
	_progress.push_back(std::move(progress));
	_done.push_back(std::move(done));
}

void Download::next() {
	if (_index == int(kPackages.size())) {
		const auto target = RuntimePath();
		QDir(target).removeRecursively();
		if (!WriteFile(_folder + u"version.txt"_q, kRuntimeVersion)
			|| !QDir().rename(
				QDir(_folder).absolutePath(),
				QDir(target).absolutePath())
			|| !UpdateSdk()) {
			finish(u"write"_q);
			return;
		}
		finish(QString());
		return;
	}
	const auto &package = kPackages[_index];
	auto request = QNetworkRequest(QUrl(QString::fromLatin1(package.url)));
	request.setTransferTimeout(kTransferTimeout);
	request.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	_reply = _manager.get(request);
	connect(_reply, &QNetworkReply::downloadProgress, this, [=](
			qint64 ready,
			qint64) {
		if (ready > kPackages[_index].size) {
			_reply->abort();
			return;
		}
		for (const auto &callback : _progress) {
			if (callback) {
				callback(_ready + ready, RuntimeDownloadSize());
			}
		}
	});
	connect(_reply, &QNetworkReply::finished, this, [=] {
		received();
	});
}

void Download::received() {
	const auto reply = base::take(_reply);
	reply->deleteLater();
	const auto &package = kPackages[_index];
	if (reply->error() != QNetworkReply::NoError) {
		LOG(("Plugins Error: download failed, %1").arg(reply->errorString()));
		finish(u"network"_q);
		return;
	}
	const auto content = reply->readAll();
	const auto hash = QCryptographicHash::hash(
		content,
		QCryptographicHash::Sha256).toHex();
	if (content.size() != package.size || hash != package.hash) {
		LOG(("Plugins Error: wrong checksum of %1.").arg(package.url));
		finish(u"checksum"_q);
		return;
	}
	const auto folder = package.library
		? (_folder + u"site/"_q)
		: _folder;
	if (!Unpack(content, folder)) {
		finish(u"write"_q);
		return;
	}
	_ready += package.size;
	++_index;
	next();
}

void Download::finish(const QString &error) {
	if (!error.isEmpty()) {
		QDir(_folder).removeRecursively();
	}
	Active = nullptr;
	deleteLater();
	for (const auto &callback : base::take(_done)) {
		if (callback) {
			callback(error);
		}
	}
}

} // namespace

QString RootPath() {
	return cWorkingDir() + u"plugins/"_q;
}

QString DataPath() {
	return RootPath() + u"data/"_q;
}

QString RuntimePath() {
	return RootPath() + u"runtime/"_q;
}

QString SdkPath() {
	return RuntimePath() + u"yoru/"_q;
}

QString PythonPath() {
#ifdef Q_OS_WIN
	return RuntimePath() + u"python.exe"_q;
#else // Q_OS_WIN
	return QStandardPaths::findExecutable(u"python3"_q);
#endif // Q_OS_WIN
}

bool RuntimeReady() {
	return (ReadFile(VersionFile()) == kRuntimeVersion)
		&& QFile::exists(PythonPath());
}

int64 RuntimeDownloadSize() {
	auto result = int64();
	for (const auto &package : kPackages) {
		result += package.size;
	}
	return result;
}

bool UpdateSdk() {
	const auto source = u":/plugins"_q;
	auto known = base::flat_set<QString>();
	auto files = QDirIterator(
		source,
		QDir::Files,
		QDirIterator::Subdirectories);
	while (files.hasNext()) {
		const auto path = files.next();
		const auto name = path.mid(source.size() + 1);
		known.emplace(name);
		const auto content = ReadFile(path);
		const auto same = QFile::exists(SdkPath() + name)
			&& (ReadFile(SdkPath() + name) == content);
		if (!same
			&& !WriteFile(SdkPath() + name, content)) {
			return false;
		}
	}
	auto stale = QDirIterator(
		SdkPath(),
		QDir::Files,
		QDirIterator::Subdirectories);
	while (stale.hasNext()) {
		const auto path = stale.next();
		if (!known.contains(path.mid(SdkPath().size()))) {
			QFile::remove(path);
		}
	}
	return !known.empty();
}

void DownloadRuntime(
		Fn<void(int64 ready, int64 total)> progress,
		Fn<void(const QString &error)> done) {
	if (const auto active = Active.data()) {
		active->subscribe(std::move(progress), std::move(done));
		return;
	}
	Active = new Download(std::move(progress), std::move(done));
}

} // namespace AyuPlugins
