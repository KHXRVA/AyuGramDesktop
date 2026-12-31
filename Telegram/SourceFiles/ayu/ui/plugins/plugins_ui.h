// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QJsonObject>

namespace Ui {
class GenericBox;
} // namespace Ui

namespace AyuMetadata {
struct PluginMetadata;
} // namespace AyuMetadata

namespace AyuPlugins {

[[nodiscard]] QString PermissionName(const QString &id);
[[nodiscard]] QString ErrorText(const QString &error);
[[nodiscard]] QString StatusText(const struct Info &info);
[[nodiscard]] QString RuntimeSizeText();

void ShowToast(
	const QString &plugin,
	const QString &kind,
	const QString &text,
	const QString &button,
	Fn<void()> callback,
	int duration);
void ShowNoticeLater(const QString &text);
void ShowLinkConfirm(const QString &plugin, const QString &url);

void ShowDialog(const QString &id, int number, const QJsonObject &data);
void UpdateDialog(const QString &id, int number, const QJsonObject &data);
void CloseDialog(const QString &id, int number);
void CloseDialogs(const QString &id);

void EnsureReady(
	Fn<void(const QString &status)> progress,
	Fn<void(bool ready)> done);
void ShowPluginBox(const QString &id);
void ShowInstallFromFile(const QString &path);
void AddInstallContent(
	not_null<Ui::GenericBox*> box,
	const QString &path,
	const AyuMetadata::PluginMetadata &metadata);

} // namespace AyuPlugins
