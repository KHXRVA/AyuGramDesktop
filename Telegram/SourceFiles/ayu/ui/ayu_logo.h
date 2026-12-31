// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace AyuAssets {

const auto MARK_ICON = u"mark"_q;
const auto BLADES_ICON = u"blades"_q;
const auto WINGS_ICON = u"wings"_q;
const auto BEAST_EYE_ICON = u"beasteye"_q;

bool loadAppIco();
[[nodiscard]] QString appIcoPath();

[[nodiscard]] QImage loadPreview(const QString &name);

[[nodiscard]] QString currentAppLogoName();
[[nodiscard]] QImage currentAppLogo();
[[nodiscard]] QImage currentAppLogoSmall();
[[nodiscard]] QImage currentAppLogoPad();

} // namespace AyuAssets
