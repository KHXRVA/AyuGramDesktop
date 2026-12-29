// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ayu_build.h"

#include "ayu_build_config.h"

namespace AyuBuild {
namespace {

constexpr auto kProjectLink = "https://github.com/KHXRVA/Yoru";
constexpr auto kChannelLink = "https://t.me/YoruGram";

} // namespace

bool IsCommunity() {
	return AYU_COMMUNITY_BUILD != 0;
}

QString VersionSuffix() {
	return IsCommunity() ? u" community"_q : QString();
}

QString ProjectLink() {
	return QString::fromLatin1(kProjectLink);
}

QString ChannelLink() {
	return QString::fromLatin1(kChannelLink);
}

QString ReleasesLink() {
	return ProjectLink() + u"/releases"_q;
}

QString UpdateFeedBase() {
	return ReleasesLink() + u"/latest/download/"_q;
}

QString UpdateFeedName() {
	return IsCommunity()
		? QString::fromLatin1("update.json")
		: QString::fromLatin1("update-regular.json");
}

} // namespace AyuBuild
