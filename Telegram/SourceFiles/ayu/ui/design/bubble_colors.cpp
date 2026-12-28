// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/design/bubble_colors.h"

#include "styles/palette.h"

#include <array>
#include <cmath>
#include <numbers>

namespace AyuDesign {
namespace {

constexpr auto kSampleSide = 96;
constexpr auto kSectors = 36;
constexpr auto kMinChroma = 0.04;
constexpr auto kMinAverageChroma = 0.015;
constexpr auto kFirstShift = 8. / 360.;
constexpr auto kSecondShift = -16. / 360.;
constexpr auto kDarkSaturation = 0.46;
constexpr auto kDarkFirstLightness = 0.45;
constexpr auto kDarkSecondLightness = 0.43;
constexpr auto kDarkMaxLuminance = 0.115;
constexpr auto kIncomingSaturation = 0.2;
constexpr auto kIncomingLightness = 0.8;

[[nodiscard]] double Luminance(const QColor &color) {
	const auto linear = [](double value) {
		return (value <= 0.03928)
			? (value / 12.92)
			: std::pow((value + 0.055) / 1.055, 2.4);
	};
	return 0.2126 * linear(color.redF())
		+ 0.7152 * linear(color.greenF())
		+ 0.0722 * linear(color.blueF());
}

[[nodiscard]] QColor FromHsl(double hue, double saturation, double lightness) {
	return QColor::fromHslF(
		float(hue - std::floor(hue)),
		float(saturation),
		float(lightness));
}

[[nodiscard]] QColor DarkBubble(double hue, double lightness) {
	auto result = FromHsl(hue, kDarkSaturation, lightness);
	while (lightness > 0.1 && Luminance(result) > kDarkMaxLuminance) {
		lightness -= 0.01;
		result = FromHsl(hue, kDarkSaturation, lightness);
	}
	return result;
}

[[nodiscard]] std::optional<double> DominantHue(const QImage &sample) {
	auto sectors = std::array<double, kSectors>();
	auto total = 0.;
	for (auto y = 0; y != sample.height(); ++y) {
		for (auto x = 0; x != sample.width(); ++x) {
			const auto color = sample.pixelColor(x, y);
			const auto [min, max] = std::minmax({
				color.redF(),
				color.greenF(),
				color.blueF(),
			});
			const auto chroma = double(max - min);
			const auto hue = double(color.hsvHueF());
			if (chroma < kMinChroma || hue < 0.) {
				continue;
			}
			const auto index = int(hue * kSectors) % kSectors;
			sectors[index] += std::pow(chroma, 1.5);
			total += chroma;
		}
	}
	const auto count = sample.width() * sample.height();
	if (!count || total / count < kMinAverageChroma) {
		return std::nullopt;
	}
	const auto at = [&](int index) {
		return sectors[(index + kSectors) % kSectors];
	};
	auto best = 0;
	auto bestWeight = 0.;
	for (auto i = 0; i != kSectors; ++i) {
		const auto weight = at(i) + (at(i - 1) + at(i + 1)) / 2.;
		if (bestWeight < weight) {
			bestWeight = weight;
			best = i;
		}
	}
	auto x = 0.;
	auto y = 0.;
	for (auto i = best - 1; i != best + 2; ++i) {
		const auto angle = 2. * std::numbers::pi * (i + 0.5) / kSectors;
		x += at(i) * std::cos(angle);
		y += at(i) * std::sin(angle);
	}
	return std::atan2(y, x) / (2. * std::numbers::pi);
}

} // namespace

QImage SampleWallpaper(const QImage &image) {
	return image.isNull()
		? QImage()
		: image.scaled(
			kSampleSide,
			kSampleSide,
			Qt::IgnoreAspectRatio,
			Qt::FastTransformation
		).convertToFormat(QImage::Format_RGB32);
}

std::optional<BubbleColors> BubbleColorsFrom(const QImage &sample) {
	const auto hue = DominantHue(sample);
	if (!hue) {
		return std::nullopt;
	}
	const auto first = *hue + kFirstShift;
	const auto second = *hue + kSecondShift;
	const auto was = st::msgOutBg->c;
	const auto dark = (was.lightnessF() < 0.5);
	if (!dark) {
		const auto lightness = double(was.lightnessF());
		const auto saturation = std::clamp(
			double(was.hslSaturationF()),
			0.5,
			0.9);
		return BubbleColors{
			.outgoing = {
				FromHsl(first, saturation, lightness),
				FromHsl(second, saturation, lightness),
			},
		};
	}
	auto incoming = FromHsl(
		second,
		kIncomingSaturation,
		st::msgInBg->c.lightnessF() * kIncomingLightness);
	incoming.setAlpha(st::msgInBg->c.alpha());
	return BubbleColors{
		.outgoing = {
			DarkBubble(first, kDarkFirstLightness),
			DarkBubble(second, kDarkSecondLightness),
		},
		.incoming = incoming,
		.dark = true,
	};
}

} // namespace AyuDesign
