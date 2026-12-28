// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#define ICON(name, value) const auto name##_ICON = QStringLiteral(value)

namespace AyuAssets {

ICON(DEFAULT, "default");
ICON(ALT, "alt");
ICON(DISCORD, "discord");
ICON(SPOTIFY, "spotify");
ICON(EXTERA, "extera");
ICON(NOTHING, "nothing");
ICON(BARD, "bard");
ICON(YAPLUS, "yaplus");
ICON(WIN95, "win95");
ICON(CHIBI, "chibi");
ICON(CHIBI2, "chibi2");
ICON(EXTERA2, "extera2");
ICON(YORU, "yoru");
ICON(YORU_SHADE, "yorushade");
ICON(MARK, "mark");
ICON(TORII, "torii");
ICON(BLADES, "blades");
ICON(WINGS, "wings");
ICON(BEAST_EYE, "beasteye");
ICON(NIGHT_FLOWER, "nightflower");
ICON(TIDE, "tide");
ICON(KITSUNE, "kitsune");
ICON(NIGHTCAT, "nightcat");

void loadAppIco();
QString appIcoPath();

QImage loadPreview(const QString& name);

QString currentAppLogoName();
QImage currentAppLogo();
QImage currentAppLogoSmall();
QImage currentAppLogoPad();

}
