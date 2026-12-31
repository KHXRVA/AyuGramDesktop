// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace YoruCrash {

[[nodiscard]] QString PreviousLogPath();

void Keep(const QByteArray &report);
[[nodiscard]] bool CrashedLastTime();
[[nodiscard]] bool CrashesAtStart();

void OfferLater();
void OpenFolder();

} // namespace YoruCrash
