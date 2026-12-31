// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace AyuPlugins {

[[nodiscard]] QString RootPath();
[[nodiscard]] QString DataPath();
[[nodiscard]] QString RuntimePath();
[[nodiscard]] QString SdkPath();
[[nodiscard]] QString PythonPath();

[[nodiscard]] bool RuntimeReady();
[[nodiscard]] int64 RuntimeDownloadSize();
[[nodiscard]] bool UpdateSdk();

void DownloadRuntime(
	Fn<void(int64 ready, int64 total)> progress,
	Fn<void(const QString &error)> done);

} // namespace AyuPlugins
