// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ayu_build.h"

namespace AyuBuild {
namespace {

constexpr auto kProjectLink = "https://github.com/KHXRVA/Yoru";
constexpr auto kChannelLink = "https://t.me/YoruGram";

} // namespace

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
	return u"update.json"_q;
}

} // namespace AyuBuild
