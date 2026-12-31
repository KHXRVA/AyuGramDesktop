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

bool processIcon(QString shortcut, QString iconPath) {
	if (!QFile::exists(shortcut)) {
		return false;
	}

	auto changed = false;

	IShellLink *pShellLink = NULL;
	IPersistFile *pPersistFile = NULL;

	HRESULT hr = CoCreateInstance(CLSID_ShellLink,
								  NULL,
								  CLSCTX_INPROC_SERVER,
								  IID_IShellLink,
								  (void**) &pShellLink);
	if (SUCCEEDED(hr)) {
		hr = pShellLink->QueryInterface(IID_IPersistFile, (void**) &pPersistFile);
		if (SUCCEEDED(hr)) {
			const auto shortcutPath = shortcut.toStdWString();

			if (SUCCEEDED(pPersistFile->Load(shortcutPath.c_str(), STGM_READWRITE))) {
				const auto icon = iconPath.toStdWString();
				WCHAR was[MAX_PATH] = { 0 };
				auto index = 0;
				const auto same = SUCCEEDED(
					pShellLink->GetIconLocation(was, MAX_PATH, &index))
					&& (index == 0)
					&& (icon == was);
				if (!same) {
					pShellLink->SetIconLocation(icon.c_str(), 0);
					changed = SUCCEEDED(
						pPersistFile->Save(shortcutPath.c_str(), TRUE));
				}
			}

			pPersistFile->Release();
		}

		pShellLink->Release();
	}
	return changed;
}

bool processLegacy(const QString &iconPath) {
	const auto appdata = QDir::fromNativeSeparators(qgetenv("APPDATA"));
	auto shortcut = appdata + "/Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar/Yoru Desktop.lnk";
	if (!QFile::exists(shortcut)) {
		shortcut = appdata + "/Microsoft/Internet Explorer/Quick Launch/User Pinned/TaskBar/Yoru.lnk";
	}
	return processIcon(shortcut, iconPath);
}

bool processNewPinned(const QString &iconPath) {
	auto changed = false;
	if (!SUCCEEDED(CoInitialize(0))) {
		return changed;
	}
	const auto coGuard = gsl::finally([]
	{
		CoUninitialize();
	});

	const auto path = Platform::AppUserModelId::PinnedIconsPath();
	const auto native = QDir::toNativeSeparators(path).toStdWString();

	const auto srcid = Platform::AppUserModelId::MyExecutablePathId();
	if (!srcid) {
		return changed;
	}

	WIN32_FIND_DATA findData;
	HANDLE findHandle = FindFirstFileEx(
		(native + L"*").c_str(),
		FindExInfoStandard,
		&findData,
		FindExSearchNameMatch,
		0,
		0);
	if (findHandle == INVALID_HANDLE_VALUE) {
		return changed;
	}

	do {
		std::wstring fname = native + findData.cFileName;
		const auto filePath = QString::fromStdWString(fname);
		if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			continue;
		}

		DWORD attributes = GetFileAttributes(fname.c_str());
		if (attributes >= 0xFFFFFFF) {
			continue; // file does not exist
		}

		auto shellLink = base::WinRT::TryCreateInstance<IShellLink>(
			CLSID_ShellLink);
		if (!shellLink) {
			continue;
		}

		auto persistFile = shellLink.try_as<IPersistFile>();
		if (!persistFile) {
			continue;
		}

		auto hr = persistFile->Load(fname.c_str(), STGM_READWRITE);
		if (!SUCCEEDED(hr)) continue;

		WCHAR dst[MAX_PATH] = {0};
		hr = shellLink->GetPath(dst, MAX_PATH, nullptr, 0);
		if (!SUCCEEDED(hr)) continue;

		if (Platform::AppUserModelId::GetUniqueFileId(dst) == srcid) {
			auto propertyStore = shellLink.try_as<IPropertyStore>();
			if (!propertyStore) {
				continue;
			}

			if (processIcon(filePath, iconPath)) {
				changed = true;
			}
		}
	} while (FindNextFile(findHandle, &findData));
	DWORD errorCode = GetLastError();
	if (errorCode && errorCode != ERROR_NO_MORE_FILES) {
		return changed;
	}
	FindClose(findHandle);
	return changed;
}

bool processNewShortcuts(const QString &iconPath) {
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

		DWORD attributes = GetFileAttributes(native.c_str());
		if (attributes >= 0xFFFFFFF) {
			continue;
		}

		if (processIcon(QString::fromStdWString(native), iconPath)) {
			changed = true;
		}
	}
	return changed;
}

void reloadAppIconFromTaskBar(bool iconChanged) {
	const auto iconPath = QDir::toNativeSeparators(AyuAssets::appIcoPath());

	const auto pinned = processNewPinned(iconPath);
	const auto shortcuts = processNewShortcuts(iconPath);
	const auto legacy = processLegacy(iconPath);

	if (iconChanged || pinned || shortcuts || legacy) {
		SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
	}
}

#endif
