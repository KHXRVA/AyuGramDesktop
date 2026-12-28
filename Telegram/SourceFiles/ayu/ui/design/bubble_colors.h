// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace AyuDesign {

struct BubbleColors {
	std::vector<QColor> outgoing;
	QColor incoming;
	bool dark = false;
};

[[nodiscard]] QImage SampleWallpaper(const QImage &image);
[[nodiscard]] std::optional<BubbleColors> BubbleColorsFrom(
	const QImage &sample);

} // namespace AyuDesign
