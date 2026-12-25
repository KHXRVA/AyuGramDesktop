// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ayu_build.h"

#include "ayu_build_config.h"
#include "ui/text/text_utilities.h"

namespace AyuBuild {
namespace {

constexpr auto kUpdateFeedBase
	= "https://github.com/KHXRVA/AyuGramDesktop/releases/latest/download/";

} // namespace

bool IsCommunity() {
	return AYU_COMMUNITY_BUILD != 0;
}

QString Tag() {
	return IsCommunity() ? QString::fromUtf8(AYU_BUILD_TAG) : QString();
}

QString Author() {
	return IsCommunity() ? QString::fromUtf8(AYU_BUILD_AUTHOR) : QString();
}

QString AuthorLink() {
	return IsCommunity() ? QString::fromUtf8(AYU_BUILD_AUTHOR_LINK) : QString();
}

QString VersionSuffix() {
	return IsCommunity() ? (QString::fromUtf8(" by ") + Tag()) : QString();
}

QString UpdateFeedBase() {
	return QString::fromLatin1(kUpdateFeedBase);
}

QString UpdateFeedName() {
	return IsCommunity()
		? QString::fromLatin1("update.json")
		: QString::fromLatin1("update-regular.json");
}

TextWithEntities ByAuthor() {
	if (!IsCommunity()) {
		return {};
	}
	return TextWithEntities{ QString::fromUtf8(" by ") }.append(
		Ui::Text::Link(Tag(), AuthorLink()));
}

} // namespace AyuBuild
