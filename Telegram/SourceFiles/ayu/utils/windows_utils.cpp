// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#ifdef Q_OS_WIN

#include "ayu/utils/windows_utils.h"

#include "ayu/ui/ayu_logo.h"
#include "base/platform/win/base_windows_winrt.h"
#include "platform/win/windows_app_user_model_id.h"

#include <propvarutil.h>
#include <ShlObj_core.h>

namespace {

bool ProcessIcon(const QString &shortcut, const QString &iconPath) {
	if (!QFile::exists(shortcut)) {
		return false;
	}

	const auto shellLink = base::WinRT::TryCreateInstance<IShellLink>(
		CLSID_ShellLink);
	if (!shellLink) {
		return false;
	}
	const auto persistFile = shellLink.try_as<IPersistFile>();
	if (!persistFile) {
		return false;
	}

	const auto shortcutPath = shortcut.toStdWString();
	if (!SUCCEEDED(persistFile->Load(shortcutPath.c_str(), STGM_READWRITE))) {
		return false;
	}

	const auto icon = iconPath.toStdWString();
	WCHAR was[MAX_PATH] = { 0 };
	auto index = 0;
	const auto same = SUCCEEDED(
		shellLink->GetIconLocation(was, MAX_PATH, &index))
		&& (index == 0)
		&& (icon == was);
	if (same) {
		return false;
	}
	shellLink->SetIconLocation(icon.c_str(), 0);
	return SUCCEEDED(persistFile->Save(shortcutPath.c_str(), TRUE));
}

bool ProcessLegacy(const QString &iconPath) {
	const auto appdata = QDir::fromNativeSeparators(qgetenv("APPDATA"));
	const auto pinned = appdata
		+ u"/Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar/"_q;
	auto shortcut = pinned + u"Yoru Desktop.lnk"_q;
	if (!QFile::exists(shortcut)) {
		shortcut = pinned + u"Yoru.lnk"_q;
	}
	return ProcessIcon(shortcut, iconPath);
}

bool ProcessNewPinned(const QString &iconPath) {
	auto changed = false;
	if (!SUCCEEDED(CoInitialize(nullptr))) {
		return changed;
	}
	const auto coGuard = gsl::finally([] {
		CoUninitialize();
	});

	const auto path = Platform::AppUserModelId::PinnedIconsPath();
	const auto native = QDir::toNativeSeparators(path).toStdWString();

	const auto srcid = Platform::AppUserModelId::MyExecutablePathId();
	if (!srcid) {
		return changed;
	}

	auto findData = WIN32_FIND_DATA();
	const auto findHandle = FindFirstFileEx(
		(native + L"*").c_str(),
		FindExInfoStandard,
		&findData,
		FindExSearchNameMatch,
		nullptr,
		0);
	if (findHandle == INVALID_HANDLE_VALUE) {
		return changed;
	}
	const auto findGuard = gsl::finally([&] {
		FindClose(findHandle);
	});

	do {
		if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			continue;
		}
		const auto fname = native + findData.cFileName;
		if (GetFileAttributes(fname.c_str()) == INVALID_FILE_ATTRIBUTES) {
			continue;
		}

		const auto shellLink = base::WinRT::TryCreateInstance<IShellLink>(
			CLSID_ShellLink);
		if (!shellLink) {
			continue;
		}

		const auto persistFile = shellLink.try_as<IPersistFile>();
		if (!persistFile
			|| !SUCCEEDED(persistFile->Load(fname.c_str(), STGM_READWRITE))) {
			continue;
		}

		WCHAR dst[MAX_PATH] = { 0 };
		if (!SUCCEEDED(shellLink->GetPath(dst, MAX_PATH, nullptr, 0))
			|| Platform::AppUserModelId::GetUniqueFileId(dst) != srcid
			|| !shellLink.try_as<IPropertyStore>()) {
			continue;
		}

		if (ProcessIcon(QString::fromStdWString(fname), iconPath)) {
			changed = true;
		}
	} while (FindNextFile(findHandle, &findData));
	return changed;
}

bool ProcessNewShortcuts(const QString &iconPath) {
	const auto path = Platform::AppUserModelId::systemShortcutPath();
	if (path.isEmpty()) {
		return false;
	}

	const auto shortcuts = {
		path + u"Yoru Desktop/Yoru.lnk"_q,
		path + u"Yoru/Yoru.lnk"_q,
		path + u"Yoru.lnk"_q,
	};
	auto changed = false;
	for (const auto &shortcut : shortcuts) {
		const auto native = QDir::toNativeSeparators(shortcut).toStdWString();
		if (GetFileAttributes(native.c_str()) == INVALID_FILE_ATTRIBUTES) {
			continue;
		}

		if (ProcessIcon(QString::fromStdWString(native), iconPath)) {
			changed = true;
		}
	}
	return changed;
}

} // namespace

void reloadAppIconFromTaskBar(bool iconChanged) {
	const auto iconPath = QDir::toNativeSeparators(AyuAssets::appIcoPath());

	const auto pinned = ProcessNewPinned(iconPath);
	const auto shortcuts = ProcessNewShortcuts(iconPath);
	const auto legacy = ProcessLegacy(iconPath);

	if (iconChanged || pinned || shortcuts || legacy) {
		SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
	}
}

#endif // Q_OS_WIN
