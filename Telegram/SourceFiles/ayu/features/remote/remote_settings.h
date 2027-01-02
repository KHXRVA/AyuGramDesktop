// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/features/remote/remote_protocol.h"
#include "ui/style/style_core_icon.h"
#include "ui/text/text_entity.h"

class PeerData;

namespace YoruRemote {

struct ShownBadge {
	const style::icon *profile = nullptr;
	const style::icon *dialogs = nullptr;
	QColor color;
	Text text;
};

enum class PluginTrust {
	Unknown,
	Verified,
	Blocked,
};

struct ShownNews {
	QString key;
	QString title;
	QString text;
	QString url;
};

void Start();
void Finish();
void AskNow();

[[nodiscard]] rpl::producer<> Changes();
[[nodiscard]] const ShownBadge *FindBadge(not_null<PeerData*> peer);
[[nodiscard]] TextWithEntities BadgeText(
	const ShownBadge &badge,
	const QString &name);
[[nodiscard]] std::optional<ShownNews> CurrentNews();
void HideNews(const QString &key);
[[nodiscard]] bool Disabled(const QString &feature);
[[nodiscard]] QString DisabledText(const QString &feature);
[[nodiscard]] bool Known();
[[nodiscard]] PluginTrust TrustOfPlugin(const QString &hash);
[[nodiscard]] QString BlockedPluginText(const QString &hash);
[[nodiscard]] QString SupportName();
[[nodiscard]] QString SupportLink(const QString &action);

} // namespace YoruRemote
