// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/message_shot/message_shot.h"

#include "ayu/ui/boxes/message_shot_box.h"
#include "ayu/ui/glass/glass_backdrop.h"
#include "ayu/ui/message_history/history_inner.h"
#include "ayu/utils/telegram_helpers.h"
#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "base/call_delayed.h"
#include "base/unixtime.h"
#include "boxes/abstract_box.h"
#include "core/ui_integration.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_emoji_statuses.h"
#include "data/data_file_origin.h"
#include "data/data_forum.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_session.h"
#include "data/stickers/data_custom_emoji.h"
#include "dialogs/ui/dialogs_video_userpic.h"
#include "history/view/media/history_view_media.h"
#include "history/view/history_view_element.h"
#include "history/view/history_view_item_preview.h"
#include "history/history.h"
#include "history/history_inner_widget.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "mainwindow.h"
#include "qguiapplication.h"
#include "ui/chat/chat_theme.h"
#include "ui/effects/path_shift_gradient.h"
#include "ui/image/image_prepare.h"
#include "ui/layers/box_content.h"
#include "ui/text/text_utilities.h"
#include "ui/empty_userpic.h"
#include "ui/painter.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"

#include "styles/style_ayu_styles.h"
#include "styles/style_chat.h"
#include "styles/style_layers.h"

namespace AyuFeatures::MessageShot {

ShotConfig *config = nullptr;

bool takingShot = false;
bool choosingTheme = false;

void setShotConfig(ShotConfig &config) {
	MessageShot::config = &config;
}

void resetShotConfig() {
	config = nullptr;
}

ShotConfig getShotConfig() {
	return *config;
}

bool ignoreRender(RenderPart part) {
	if (!config) {
		return false;
	}

	const auto &s = AyuSettings::getInstance().messageShotSettings();
	return isTakingShot()
		&& ((part == RenderPart::Date && !s.showDate())
			|| (part == RenderPart::Reactions && !s.showReactions())
			|| (part == RenderPart::HeaderDecorations
				&& !s.showHeaderDecorations()));
}

bool isTakingShot() {
	return takingShot;
}

bool setChoosingTheme(bool val) {
	choosingTheme = val;
	return choosingTheme;
}

bool isChoosingTheme() {
	return choosingTheme;
}

class MessageShotDelegate final : public HistoryView::DefaultElementDelegate
{
public:
	MessageShotDelegate(
		not_null<QWidget*> parent,
		not_null<Ui::ChatStyle*> st,
		Fn<void()> update,
		not_null<History*> history);

	bool elementAnimationsPaused() override;
	not_null<Ui::PathShiftGradient*> elementPathShiftGradient() override;
	HistoryView::Context elementContext() override;
	bool elementHideReply(not_null<const HistoryView::Element*> view) override;
	HistoryView::ElementChatMode elementChatMode() override;

private:
	const QPointer<QWidget> _parent;
	const std::unique_ptr<Ui::PathShiftGradient> _pathGradient;
	not_null<History*> _history;

};

MessageShotDelegate::MessageShotDelegate(
		not_null<QWidget*> parent,
		not_null<Ui::ChatStyle*> st,
		Fn<void()> update,
		not_null<History*> history)
: _parent(parent.get())
, _pathGradient(HistoryView::MakePathShiftGradient(st, update))
, _history(history) {
}

bool MessageShotDelegate::elementAnimationsPaused() {
	return _parent && _parent->window()->isActiveWindow();
}

auto MessageShotDelegate::elementPathShiftGradient()
-> not_null<Ui::PathShiftGradient*> {
	return _pathGradient.get();
}

HistoryView::Context MessageShotDelegate::elementContext() {
	return HistoryView::Context::AdminLog;
}

bool MessageShotDelegate::elementHideReply(
		not_null<const HistoryView::Element*> view) {
	if (const auto reply = view->data()->Get<HistoryMessageReply>()) {
		const auto replyToPeerId = reply->externalPeerId()
			? reply->externalPeerId()
			: _history->peer->id;

		if (reply->fields().manualQuote) {
			return false;
		} else if (replyToPeerId == _history->peer->id) {
			const auto forum = _history->asForum();
			return forum && forum->topicFor(reply->messageId());
		}
	}
	return false;
}

HistoryView::ElementChatMode MessageShotDelegate::elementChatMode() {
	using Mode = HistoryView::ElementChatMode;
	return Mode::Wide;
}

QImage removeEmptySpaceAround(const QImage &original) {
	if (original.isNull()) {
		return {};
	}

	const auto image = (original.format()
			== QImage::Format_ARGB32_Premultiplied)
		? original
		: original.convertToFormat(QImage::Format_ARGB32_Premultiplied);

	auto minX = image.width();
	auto minY = image.height();
	auto maxX = 0;
	auto maxY = 0;

	for (auto y = 0; y < image.height(); ++y) {
		const auto line = reinterpret_cast<const QRgb*>(
			image.constScanLine(y));
		for (auto x = 0; x < image.width(); ++x) {
			if (qAlpha(line[x]) != 0) {
				minX = std::min(minX, x);
				minY = std::min(minY, y);
				maxX = std::max(maxX, x);
				maxY = std::max(maxY, y);
			}
		}
	}

	if (minX > maxX || minY > maxY) {
		LOG(("Image is fully transparent ?"));
		return {};
	}

	return image.copy(
		QRect(minX, minY, maxX - minX + 1, maxY - minY + 1));
}

int shotPadding() {
	return AyuUiSettings::isClassicDesign()
		? st::messageShotPadding
		: st::webLookShotPadding;
}

QImage addPadding(const QImage &original) {
	if (original.isNull()) {
		return {};
	}

	const auto ratio = style::DevicePixelRatio();
	const auto padding = shotPadding();
	auto paddedImage = QImage(
		original.width() + 2 * padding * ratio,
		original.height() + 2 * padding * ratio,
		QImage::Format_ARGB32_Premultiplied);
	paddedImage.setDevicePixelRatio(ratio);
	paddedImage.fill(Qt::transparent);

	auto painter = QPainter(&paddedImage);
	painter.drawImage(padding, padding, original);
	painter.end();

	return paddedImage;
}

std::shared_ptr<Ui::ChatStyle> makeWindowChatStyle(
		not_null<Window::SessionController*> controller) {
	// The window's own style has its colors changed in the plain chat mode.
	const auto theme = controller->chatStyleTheme();
	const auto palette = theme ? theme->palette() : nullptr;
	return std::make_shared<Ui::ChatStyle>(palette
		? not_null<const style::palette*>(palette)
		: style::main_palette::get());
}

QColor makeDefaultBackgroundColor() {
	if (Window::Theme::IsNightMode()) {
		return st::boxBg->c.lighter(175);
	}

	return st::boxBg->c.darker(110);
}

namespace {

[[nodiscard]] QImage renderPatternBackground(
		const Ui::ChatThemeBackground &background,
		QSize area,
		int tileSize) {
	const auto ratio = style::DevicePixelRatio();
	const auto &gradient = background.gradientForFill;
	auto result = gradient.isNull()
		? QImage(area * ratio, QImage::Format_ARGB32_Premultiplied)
		: gradient.scaled(
			area * ratio,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation).convertToFormat(
				QImage::Format_ARGB32_Premultiplied);
	if (gradient.isNull()) {
		result.fill(Qt::transparent);
	}
	result.setDevicePixelRatio(ratio);
	if (background.prepared.isNull()) {
		return result;
	}

	auto p = QPainter(&result);
	if (!gradient.isNull()) {
		if (background.patternOpacity >= 0.) {
			p.setCompositionMode(QPainter::CompositionMode_SoftLight);
			p.setOpacity(background.patternOpacity);
		} else {
			p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		}
	}
	auto tile = background.prepared.scaled(
		tileSize * ratio,
		tileSize * ratio,
		Qt::KeepAspectRatio,
		Qt::SmoothTransformation);
	tile.setDevicePixelRatio(ratio);
	const auto w = tile.width() / float64(ratio);
	const auto h = tile.height() / float64(ratio);
	const auto cx = int(std::ceil(area.width() / w));
	const auto cols = ((cx / 2) * 2) + 1;
	const auto rows = int(std::ceil(area.height() / h));
	const auto xshift = (area.width() - cols * w) / 2.;
	for (auto y = 0; y != rows; ++y) {
		for (auto x = 0; x != cols; ++x) {
			p.drawImage(QPointF(xshift + x * w, y * h), tile);
		}
	}
	if (!gradient.isNull()
		&& background.patternOpacity < 0.
		&& background.patternOpacity > -1.) {
		p.setCompositionMode(QPainter::CompositionMode_SourceOver);
		p.setOpacity(1. + background.patternOpacity);
		p.fillRect(QRect(QPoint(), area), Qt::black);
	}
	p.end();
	return result;
}

} // namespace

QImage renderBackground(
		not_null<Window::SessionController*> controller,
		QSize size) {
	const auto chosen = getPersistedBackground();
	const auto background = chosen
		? *chosen
		: Window::Theme::IsNightMode()
		? Ui::ChatThemeBackground{
			.colorForFill = makeDefaultBackgroundColor(),
		}
		: defaultThemeBackground();
	auto result = QImage(
		size * style::DevicePixelRatio(),
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(style::DevicePixelRatio());
	result.fill(background.colorForFill.value_or(
		makeDefaultBackgroundColor()));
	if (background.colorForFill) {
		return result;
	}
	const auto chat = controller->content()->size();
	const auto area = size.expandedTo(chat);
	const auto shift = QPoint(
		(area.width() - size.width()) / 2,
		(area.height() - size.height()) / 2);
	if (background.isPattern) {
		QPainter(&result).drawImage(
			-shift,
			renderPatternBackground(
				background,
				area,
				std::max(chat.height(), 1)));
		return result;
	}
	const auto request = Ui::CacheBackgroundRequest{
		.background = background,
		.area = area,
	};
	if (request) {
		const auto cache = Ui::CacheBackground(request);
		QPainter(&result).drawImage(
			QPoint(cache.x, cache.y) - shift,
			cache.image);
	}
	return result;
}

QString DisplayNameFor(not_null<PeerData*> peer) {
	if (isTakingShot()
		&& AyuSettings::getInstance().messageShotSettings().useUsernames()) {
		const auto username = peer->username();
		if (!username.isEmpty()) {
			return username;
		}
	}
	return peer->name();
}

bool ShouldBlurNames() {
	return isTakingShot()
		&& AyuSettings::getInstance().messageShotSettings().blurNames();
}

QImage BlurImage(QImage image, int radius) {
	if (image.isNull()) {
		return image;
	}
	if (image.format() != QImage::Format_ARGB32_Premultiplied) {
		image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	}
	return Images::BlurLargeImage(std::move(image), radius);
}

void BlurPaintedRegion(QPainter &p, const QRect &rect) {
	if (rect.isEmpty()) {
		return;
	}
	const auto device = p.device();
	if (!device || device->devType() != QInternal::Image) {
		return;
	}
	const auto image = static_cast<QImage*>(device);
	const auto ratio = image->devicePixelRatio();
	const auto pad = 2;
	const auto padded = rect.marginsAdded(QMargins(pad, pad, pad, pad));
	const auto deviceRect = p.combinedTransform()
		.mapRect(QRectF(padded))
		.toAlignedRect()
		.intersected(image->rect());
	if (deviceRect.isEmpty()) {
		return;
	}
	auto part = image->copy(deviceRect);
	part = BlurImage(std::move(part), int(st::msgNameFont->height * ratio / 2));
	part.setDevicePixelRatio(ratio);
	p.save();
	p.resetTransform();
	p.setOpacity(1.);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.drawImage(QPointF(deviceRect.topLeft()) / ratio, part);
	p.restore();
}

int GradientPresetsCount() {
	return 7;
}

QLinearGradient GradientPreset(int index, const QRect &rect) {
	auto gradient = QLinearGradient(rect.topLeft(), rect.bottomRight());
	switch (index) {
	case 1:
		gradient.setColorAt(0., QColor(0x8E, 0x2D, 0xE2));
		gradient.setColorAt(1., QColor(0xE1, 0x00, 0xFF));
		break;
	case 2:
		gradient.setColorAt(0., QColor(0x21, 0x93, 0xB0));
		gradient.setColorAt(1., QColor(0x6D, 0xD5, 0xED));
		break;
	case 3:
		gradient.setColorAt(0., QColor(0xFF, 0x51, 0x2F));
		gradient.setColorAt(1., QColor(0xF0, 0x98, 0x19));
		break;
	case 4:
		gradient.setColorAt(0., QColor(0x11, 0x99, 0x8E));
		gradient.setColorAt(1., QColor(0x38, 0xEF, 0x7D));
		break;
	case 5:
		gradient.setColorAt(0., QColor(0x0F, 0x20, 0x27));
		gradient.setColorAt(1., QColor(0x2C, 0x53, 0x64));
		break;
	case 6:
		gradient.setColorAt(0., QColor(0xEE, 0x9C, 0xA7));
		gradient.setColorAt(1., QColor(0xFF, 0xDD, 0xE1));
		break;
	default:
		gradient.setColorAt(0., makeDefaultBackgroundColor());
		gradient.setColorAt(1., makeDefaultBackgroundColor());
		break;
	}
	return gradient;
}

namespace {

constexpr auto kCardRadius = 16;
constexpr auto kCardPadding = 10;
constexpr auto kCardSpacing = 12;
constexpr auto kOuterPadding = 32;
constexpr auto kShadowRadius = 18;
constexpr auto kShadowShift = 6;
constexpr auto kShadowStepAlpha = 5;
constexpr auto kCodeRadius = 14;
constexpr auto kCodeHeaderHeight = 42;
constexpr auto kCodeDotSize = 12;
constexpr auto kCodeDotTop = 14;
constexpr auto kCodeDotSpacing = 20;
constexpr auto kCodePadding = 16;
constexpr auto kCodeLineSkip = 8;
constexpr auto kCodeMinWidth = 300;
constexpr auto kCodeTextOpacity = 0.92;
constexpr auto kCodeTimeOpacity = 0.4;
constexpr auto kCodeColonOpacity = 0.6;
constexpr auto kCodeNameMinLightness = 0.68;
constexpr auto kCodeSpoilerChar = QChar(0x2588);
constexpr auto kGlassBlurRadius = 24;
constexpr auto kGlassOpacity = 0.72;
constexpr auto kWallpaperMinScale = 0.4;
constexpr auto kHiddenPreset = 8;
constexpr auto kPreloadTimeout = crl::time(3000);
constexpr auto kRefreshDelays = { crl::time(500), crl::time(1500) };

struct Wallpaper {
	Window::SessionController *controller = nullptr;
	Ui::ChatTheme *theme = nullptr;
	QSize size;
	bool stock = false;
	bool visible = true;
};

struct RenderedPart {
	QImage image;
	bool attachedToPrevious = false;
};

[[nodiscard]] QRect ContentBounds(const QImage &image) {
	auto minX = image.width();
	auto minY = image.height();
	auto maxX = -1;
	auto maxY = -1;
	for (auto y = 0; y != image.height(); ++y) {
		const auto line = reinterpret_cast<const uint32*>(image.constScanLine(y));
		for (auto x = 0; x != image.width(); ++x) {
			if (line[x] >> 24) {
				minX = std::min(minX, x);
				maxX = std::max(maxX, x);
				minY = std::min(minY, y);
				maxY = std::max(maxY, y);
			}
		}
	}
	return (maxX < 0) ? QRect() : QRect(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

[[nodiscard]] QColor CardColor() {
	return Window::Theme::IsNightMode()
		? st::boxBg->c.lighter(130)
		: st::boxBg->c;
}

void PaintShadow(QPainter &p, const QRect &rect, int radius) {
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, kShadowStepAlpha));
	for (auto i = kShadowRadius; i > 0; --i) {
		p.drawRoundedRect(
			rect.translated(0, kShadowShift).marginsAdded({ i, i, i, i }),
			radius + i,
			radius + i);
	}
}

void PaintCard(
		QPainter &p,
		const QRect &rect,
		int radius,
		const QImage &blurred) {
	PaintShadow(p, rect, radius);
	auto hq = PainterHighQualityEnabler(p);
	auto tint = CardColor();
	p.setPen(Qt::NoPen);
	if (!blurred.isNull()) {
		auto brush = QBrush(blurred);
		brush.setTransform(QTransform::fromScale(
			1. / style::DevicePixelRatio(),
			1. / style::DevicePixelRatio()));
		p.setBrush(brush);
		p.drawRoundedRect(rect, radius, radius);
		tint.setAlphaF(kGlassOpacity);
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
}

void PaintBackground(
		QPainter &p,
		const QRect &rect,
		int gradientPreset,
		const Wallpaper &wallpaper) {
	if (wallpaper.stock) {
		p.drawImage(
			rect.topLeft(),
			renderBackground(wallpaper.controller, rect.size()));
		return;
	} else if (gradientPreset > 0
		|| !wallpaper.theme
		|| wallpaper.size.isEmpty()) {
		p.fillRect(rect, GradientPreset(gradientPreset, rect));
		return;
	}
	const auto full = wallpaper.size;
	const auto scale = std::max({
		rect.width() / float64(full.width()),
		rect.height() / float64(full.height()),
		kWallpaperMinScale,
	});
	p.fillRect(rect, makeDefaultBackgroundColor());
	p.save();
	p.setClipRect(rect);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.translate(QRectF(rect).center());
	p.scale(scale, scale);
	p.translate(-full.width() / 2., -full.height() / 2.);
	Window::SectionWidget::PaintBackground(
		p,
		wallpaper.theme,
		full,
		QRect(QPoint(), full),
		true);
	p.restore();
}

[[nodiscard]] QImage MakeCanvas(
		QSize size,
		int gradientPreset,
		const Wallpaper &wallpaper) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		size * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(Qt::transparent);
	if (wallpaper.visible) {
		auto p = QPainter(&result);
		PaintBackground(p, QRect(QPoint(), size), gradientPreset, wallpaper);
	}
	return result;
}

[[nodiscard]] QImage MakeBlurred(const QImage &canvas) {
	auto result = BlurImage(
		canvas.copy(),
		kGlassBlurRadius * style::DevicePixelRatio());
	result.setDevicePixelRatio(1.);
	return result;
}

[[nodiscard]] QImage ComposeClassic(
		const std::vector<RenderedPart> &parts,
		const Wallpaper &wallpaper,
		int gradientPreset) {
	const auto ratio = style::DevicePixelRatio();
	auto width = 0;
	auto height = 0;
	for (const auto &part : parts) {
		width = std::max(width, int(part.image.width() / ratio));
		height += part.image.height() / ratio;
	}
	if (!width || !height) {
		return {};
	}
	auto stacked = QImage(width * ratio, height * ratio, QImage::Format_ARGB32_Premultiplied);
	stacked.setDevicePixelRatio(ratio);
	stacked.fill(Qt::transparent);
	{
		auto q = QPainter(&stacked);
		auto y = 0;
		for (const auto &part : parts) {
			q.drawImage(0, y, part.image);
			y += part.image.height() / ratio;
		}
	}
	auto result = addPadding(stacked);
	auto withBackground = MakeCanvas(
		result.size() / ratio,
		gradientPreset,
		wallpaper);
	QPainter(&withBackground).drawImage(0, 0, result);
	return withBackground;
}

[[nodiscard]] QImage ComposeCards(
		const std::vector<RenderedPart> &parts,
		const Wallpaper &wallpaper,
		int gradientPreset) {
	const auto ratio = style::DevicePixelRatio();
	struct Card {
		std::vector<const RenderedPart*> parts;
		int width = 0;
		int height = 0;
	};
	auto cards = std::vector<Card>();
	for (const auto &part : parts) {
		if (cards.empty() || !part.attachedToPrevious) {
			cards.push_back({});
		}
		auto &card = cards.back();
		card.parts.push_back(&part);
		card.width = std::max(card.width, int(part.image.width() / ratio));
		card.height += part.image.height() / ratio;
	}
	auto contentWidth = 0;
	auto contentHeight = 0;
	for (const auto &card : cards) {
		contentWidth = std::max(contentWidth, card.width + kCardPadding * 2);
		contentHeight += card.height + kCardPadding * 2;
	}
	contentHeight += kCardSpacing * std::max(int(cards.size()) - 1, 0);
	const auto totalWidth = contentWidth + kOuterPadding * 2;
	const auto totalHeight = contentHeight + kOuterPadding * 2;
	auto result = MakeCanvas(
		{ totalWidth, totalHeight },
		gradientPreset,
		wallpaper);
	const auto blurred = wallpaper.visible ? MakeBlurred(result) : QImage();
	auto q = QPainter(&result);
	auto y = kOuterPadding;
	for (const auto &card : cards) {
		const auto rect = QRect(
			kOuterPadding,
			y,
			contentWidth,
			card.height + kCardPadding * 2);
		PaintCard(q, rect, kCardRadius, blurred);
		auto partY = rect.y() + kCardPadding;
		for (const auto part : card.parts) {
			q.drawImage(rect.x() + kCardPadding, partY, part->image);
			partY += part->image.height() / ratio;
		}
		y += rect.height() + kCardSpacing;
	}
	return result;
}

struct CodeLine {
	Ui::Text::String text;
	QColor name;
};

[[nodiscard]] QColor CodeWhite(float64 opacity) {
	auto result = QColor(255, 255, 255);
	result.setAlphaF(opacity);
	return result;
}

[[nodiscard]] QColor CodeNameColor(QColor color) {
	const auto hsl = color.toHsl();
	return (hsl.lightnessF() < kCodeNameMinLightness)
		? QColor::fromHslF(
			std::max(hsl.hslHueF(), 0.f),
			hsl.hslSaturationF(),
			kCodeNameMinLightness)
		: color;
}

[[nodiscard]] const style::TextStyle &CodeTextStyle() {
	static const auto result = [] {
		auto style = st::defaultTextStyle;
		style.font = st::boxTextFont->monospace();
		return style;
	}();
	return result;
}

[[nodiscard]] TextWithEntities CodeMessageText(
		not_null<HistoryItem*> item,
		bool revealSpoilers) {
	if (item->isService()) {
		return { item->notificationText().text };
	}
	auto result = item->translatedText();
	auto hidden = std::vector<std::pair<int, int>>();
	if (!revealSpoilers) {
		for (const auto &entity : result.entities) {
			if (entity.type() != EntityType::Spoiler) {
				continue;
			}
			const auto from = entity.offset();
			const auto till = std::min(
				from + entity.length(),
				int(result.text.size()));
			for (auto i = from; i < till; ++i) {
				if (!result.text[i].isSpace()) {
					result.text[i] = kCodeSpoilerChar;
				}
			}
			hidden.emplace_back(from, till);
		}
	}
	const auto drop = ranges::remove_if(result.entities, [&](
			const EntityInText &entity) {
		return (entity.type() != EntityType::CustomEmoji)
			|| ranges::any_of(hidden, [&](const auto &range) {
				return (entity.offset() < range.second)
					&& (entity.offset() + entity.length() > range.first);
			});
	});
	result.entities.erase(drop, result.entities.end());

	const auto media = item->media();
	if (!media || media->webpage()) {
		return result.text.isEmpty()
			? TextWithEntities{ item->notificationText().text }
			: result;
	}
	const auto title = media->toPreview({
		.hideCaption = true,
		.generateImages = false,
	}).text.text;
	if (title.isEmpty() || title == result.text) {
		return result;
	}
	auto full = TextWithEntities{ '[' + title + ']' };
	if (!result.text.isEmpty()) {
		full.append(' ').append(std::move(result));
	}
	return full;
}

[[nodiscard]] QString CodeSenderName(not_null<HistoryItem*> item) {
	if (item->isService()) {
		return QString();
	} else if (ShouldBlurNames()) {
		return u"user"_q;
	} else if (const auto from = item->displayFrom()) {
		const auto name = DisplayNameFor(from);
		const auto &shot = AyuSettings::getInstance().messageShotSettings();
		return (shot.useUsernames()
			&& !from->username().isEmpty()
			&& name == from->username())
			? ('@' + name)
			: name;
	} else if (const auto info = item->displayHiddenSenderInfo()) {
		return info->name;
	}
	return QString();
}

[[nodiscard]] CodeLine MakeCodeLine(
		const QString &time,
		const QString &name,
		TextWithEntities status,
		TextWithEntities text,
		const QColor &color,
		const Ui::Text::MarkedContext &context) {
	constexpr auto options = TextParseOptions{
		TextParseMultiline,
		0,
		0,
		Qt::LeftToRight,
	};
	auto full = TextWithEntities();
	if (!time.isEmpty()) {
		full.append(Ui::Text::Colorized(time + ' ', 1));
	}
	if (!name.isEmpty()) {
		full.append(Ui::Text::Colorized(Ui::Text::Semibold(name), 2));
		if (!status.empty()) {
			full.append(' ').append(
				Ui::Text::Colorized(std::move(status), 2));
		}
		full.append(Ui::Text::Colorized(u": "_q, 3));
	}
	full.append(std::move(text));
	auto result = CodeLine{
		.text = Ui::Text::String(1),
		.name = CodeNameColor(color),
	};
	result.text.setMarkedText(CodeTextStyle(), full, options, context);
	return result;
}

[[nodiscard]] CodeLine MakeCodeLine(
		not_null<HistoryItem*> item,
		not_null<const Ui::ChatStyle*> st) {
	const auto &settings = AyuSettings::getInstance();
	const auto &shot = settings.messageShotSettings();
	const auto from = item->displayFrom();
	const auto statusId = (from
		&& !item->isService()
		&& !ShouldBlurNames()
		&& !settings.hidePremiumStatuses())
		? from->emojiStatusId()
		: EmojiStatusId();
	const auto statusDocumentId = statusId.collectible
		? statusId.collectible->documentId
		: statusId.documentId;
	return MakeCodeLine(
		(shot.showDate()
			? formatMessageTime(
				base::unixtime::parse(item->date()).time())
			: QString()),
		CodeSenderName(item),
		(statusDocumentId
			? Data::SingleCustomEmoji(statusDocumentId)
			: TextWithEntities()),
		CodeMessageText(item, shot.revealSpoilers()),
		Ui::FromNameFg(
			st,
			false,
			item->colorIndex(),
			item->colorCollectible()),
		Core::TextContext({
			.session = &item->history()->session(),
			.repaint = [] {},
		}));
}

[[nodiscard]] QImage ComposeCodeWindow(
		const std::vector<CodeLine> &lines,
		int maxWidth,
		const Wallpaper &wallpaper,
		int gradientPreset) {
	const auto padding = style::ConvertScale(kCodePadding);
	const auto header = style::ConvertScale(kCodeHeaderHeight);
	const auto radius = style::ConvertScale(kCodeRadius);
	const auto skip = style::ConvertScale(kCodeLineSkip);
	const auto dot = style::ConvertScale(kCodeDotSize);
	auto width = std::min(style::ConvertScale(kCodeMinWidth), maxWidth);
	for (const auto &line : lines) {
		width = std::max(width, std::min(line.text.maxWidth(), maxWidth));
	}
	auto height = skip * std::max(int(lines.size()) - 1, 0);
	for (const auto &line : lines) {
		height += line.text.countHeight(width);
	}
	const auto card = QRect(
		kOuterPadding,
		kOuterPadding,
		width + padding * 2,
		header + height + padding);
	auto result = MakeCanvas(
		card.size().grownBy({
			kOuterPadding,
			kOuterPadding,
			kOuterPadding,
			kOuterPadding }),
		gradientPreset,
		wallpaper);
	auto p = QPainter(&result);
	PaintShadow(p, card, radius);
	{
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x1E, 0x1E, 0x2E));
		p.drawRoundedRect(card, radius, radius);
		auto x = card.x() + padding;
		for (const auto &color : {
			QColor(0xFF, 0x5F, 0x56),
			QColor(0xFF, 0xBD, 0x2E),
			QColor(0x27, 0xC9, 0x3F) }) {
			p.setBrush(color);
			p.drawEllipse(
				x,
				card.y() + style::ConvertScale(kCodeDotTop),
				dot,
				dot);
			x += style::ConvertScale(kCodeDotSpacing);
		}
	}
	const auto time = QPen(CodeWhite(kCodeTimeOpacity));
	const auto colon = QPen(CodeWhite(kCodeColonOpacity));
	auto y = card.y() + header;
	for (const auto &line : lines) {
		const auto name = QPen(line.name);
		auto colors = std::array{
			Ui::Text::SpecialColor{ &time, &time },
			Ui::Text::SpecialColor{ &name, &name },
			Ui::Text::SpecialColor{ &colon, &colon },
		};
		p.setPen(CodeWhite(kCodeTextOpacity));
		line.text.draw(p, {
			.position = { card.x() + padding, y },
			.availableWidth = width,
			.colors = colors,
			.now = crl::now(),
			.paused = true,
		});
		y += line.text.countHeight(width) + skip;
	}
	return result;
}

void PaintShotUserpic(
		QPainter &p,
		not_null<HistoryItem*> message,
		base::flat_map<not_null<PeerData*>, Ui::PeerUserpicView> &userpics,
		int x,
		int y,
		int outerWidth,
		int size,
		bool paused) {
	const auto &shot = AyuSettings::getInstance().messageShotSettings();
	const auto mode = shot.avatarMode();
	if (mode == 3) {
		return;
	}
	const auto from = message->displayFrom();
	const auto info = from ? nullptr : message->displayHiddenSenderInfo();
	if (!from && !info) {
		return;
	}
	const auto paintOriginal = [&](QPainter &q, int px, int py) {
		if (from) {
			Dialogs::Ui::PaintUserpic(
				q,
				from,
				nullptr,
				userpics[from],
				px,
				py,
				outerWidth,
				size,
				paused);
		} else if (info->customUserpic.empty()) {
			info->emptyUserpic.paintCircle(q, px, py, outerWidth, size);
		}
	};
	if (mode == 1) {
		const auto name = from ? DisplayNameFor(from) : info->name;
		const auto colorIndex = from
			? from->colorIndex()
			: Ui::EmptyUserpic::ColorIndex(0);
		Ui::EmptyUserpic(
			Ui::EmptyUserpic::UserpicColor(colorIndex),
			name
		).paintCircle(p, x, y, outerWidth, size);
		return;
	} else if (mode == 2) {
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Window::Theme::IsNightMode()
			? QColor(0x4A, 0x4A, 0x4A)
			: QColor(0xBD, 0xBD, 0xBD));
		p.drawEllipse(QRect(x, y, size, size));
		return;
	}
	if (!shot.blurAvatars()) {
		paintOriginal(p, x, y);
		return;
	}
	const auto ratio = style::DevicePixelRatio();
	auto image = QImage(size * ratio, size * ratio, QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(ratio);
	image.fill(Qt::transparent);
	{
		auto q = QPainter(&image);
		paintOriginal(q, 0, 0);
	}
	image = BlurImage(std::move(image), size * ratio / 4);
	auto masked = QImage(size * ratio, size * ratio, QImage::Format_ARGB32_Premultiplied);
	masked.setDevicePixelRatio(ratio);
	masked.fill(Qt::transparent);
	{
		auto q = QPainter(&masked);
		auto hq = PainterHighQualityEnabler(q);
		q.setPen(Qt::NoPen);
		q.setBrush(Qt::white);
		q.drawEllipse(QRect(0, 0, size, size));
		q.setCompositionMode(QPainter::CompositionMode_SourceIn);
		q.drawImage(0, 0, image);
	}
	p.drawImage(x, y, masked);
}

struct ShotState {
	QPointer<QWidget> box;
	Fn<void(bool)> render;
	std::shared_ptr<void> media;
	bool finished = false;
	rpl::lifetime loading;
	rpl::lifetime lifetime;
};

void FinishPreload(std::shared_ptr<ShotState> state) {
	if (!state || state->finished || !state->render || !state->box) {
		return;
	}
	state->finished = true;
	state->loading.destroy();
	state->render(true);
	for (const auto delay : kRefreshDelays) {
		base::call_delayed(delay, state->box.data(), [=] {
			if (state->render) {
				state->render(true);
			}
		});
	}
}

} // namespace

void Make(
		not_null<QWidget*> box,
		const ShotConfig &config,
		const Fn<void(QImage&, bool)> &callback) {
	const auto controller = config.controller;
	const auto st = config.st;
	auto messages = config.messages;

	if (messages.empty()) {
		return;
	}

	// remove deleted messages
	const auto &data = controller->session().data();
	const auto removed = std::ranges::remove_if(messages, [&](
			const auto &message) {
		return !data.message(message->fullId());
	});
	messages.erase(removed.begin(), removed.end());

	if (messages.empty()) {
		return;
	}

	struct CreatedViews {
		std::shared_ptr<MessageShotDelegate> delegate;
		std::unordered_map<
			not_null<HistoryItem*>,
			std::shared_ptr<HistoryView::Element>> list;
	};
	const auto createdViews = std::make_shared<CreatedViews>();
	const auto weakBox = QPointer<QWidget>(box.get());
	createdViews->delegate = std::make_shared<MessageShotDelegate>(
		box,
		st.get(),
		[=] {
			if (weakBox) {
				weakBox->update();
			}
		},
		messages.front()->history());
	createdViews->list.reserve(messages.size());
	for (const auto &message : messages) {
		createdViews->list.emplace(
			message,
			message->createView(createdViews->delegate.get()));
	}

	const auto getView = [createdViews](not_null<HistoryItem*> msg) {
		return createdViews->list.at(msg).get();
	};

	// recalculate blocks
	if (messages.size() > 1) {
		auto currentMsg = messages[0].get();

		for (auto i = 1; i != messages.size(); ++i) {
			const auto nextMsg = messages[i].get();
			if (getView(nextMsg)->isHidden()) {
				getView(nextMsg)->setDisplayDate(false);
			} else {
				const auto viewDate = getView(currentMsg)->dateTime();
				const auto nextDate = getView(nextMsg)->dateTime();
				getView(nextMsg)->setDisplayDate(
					nextDate.date() != viewDate.date());
				const auto attached = getView(nextMsg)->computeIsAttachToPrevious(
					getView(currentMsg));
				getView(nextMsg)->setAttachToPrevious(attached, getView(currentMsg));
				getView(currentMsg)->setAttachToNext(attached, getView(nextMsg));
				currentMsg = nextMsg;
			}
		}

		getView(messages[messages.size() - 1])->setAttachToNext(false);
	} else {
		getView(messages[0])->setAttachToPrevious(false);
		getView(messages[0])->setAttachToNext(false);
	}

	const auto &shotSettings = AyuSettings::getInstance().messageShotSettings();
	const auto shotStyle = shotSettings.shotStyle();
	const auto codeStyle = (shotStyle == 2);

	struct MediaPreload {
		std::vector<std::shared_ptr<Data::PhotoMedia>> photos;
		std::vector<std::shared_ptr<Data::DocumentMedia>> documents;
		base::flat_map<not_null<PeerData*>, Ui::PeerUserpicView> userpics;
	};
	auto preload = std::make_shared<MediaPreload>();

	for (const auto &message : messages) {
		if (codeStyle) {
			break;
		}
		const auto from = message->displayFrom();
		if (from && !preload->userpics.contains(from)) {
			preload->userpics.emplace(from, from->createUserpicView());
		}
		if (!message->media()) {
			continue;
		}
		const auto origin = Data::FileOrigin(message->fullId());
		if (const auto photo = message->media()->photo()) {
			auto media = photo->activeMediaView()
				? photo->activeMediaView()
				: photo->createMediaView();
			if (!media->loaded()) {
				photo->load(origin, LoadFromCloudOrLocal, false);
			}
			preload->photos.push_back(std::move(media));
		} else if (const auto document = message->media()->document()) {
			auto media = document->activeMediaView()
				? document->activeMediaView()
				: document->createMediaView();
			if (document->hasThumbnail() && !media->thumbnail()) {
				document->loadThumbnail(origin);
			}
			if (document->sticker() && !media->loaded()) {
				document->save(origin, QString());
			}
			preload->documents.push_back(std::move(media));
		}
	}

	const auto gradientPreset = shotSettings.gradientPreset();
	const auto showBackground = shotSettings.showBackground();
	const auto ownTheme = (shotSettings.embeddedThemeType() != -1)
		|| (shotSettings.cloudThemeId() != 0);
	const auto sidePadding = (shotStyle == 1)
		? (kOuterPadding + kCardPadding)
		: (shotStyle == 2)
		? (kOuterPadding + style::ConvertScale(kCodePadding))
		: shotPadding();
	const auto boxSkip = st::boxPadding.left() + st::boxPadding.right();
	const auto shotWidth = std::clamp(
		controller->widget()->width()
			- boxSkip * 4
			- sidePadding * 2,
		st::msgMinWidth,
		st::msgMaxWidth + boxSkip);

	const auto makeWallpaper = [=] {
		const auto content = controller->content();
		return Wallpaper{
			.controller = controller.get(),
			.theme = controller->currentChatTheme().get(),
			.size = (AyuGlass::Enabled()
				? AyuGlass::Canvas(content).size()
				: content->size()),
			.stock = !showBackground,
			.visible = (gradientPreset != kHiddenPreset)
				|| !showBackground,
		};
	};
	const auto codeLines = std::make_shared<std::vector<CodeLine>>();
	const auto render = [=, messages = std::move(messages)](bool final) {
		takingShot = true;

		const auto width = shotWidth;
		const auto ratio = style::DevicePixelRatio();

		if (codeStyle) {
			if (codeLines->empty()) {
				codeLines->reserve(messages.size());
				for (const auto &message : messages) {
					codeLines->push_back(MakeCodeLine(message, st.get()));
				}
			}
			takingShot = false;
			auto result = ComposeCodeWindow(
				*codeLines,
				width,
				makeWallpaper(),
				gradientPreset);
			callback(result, final);
			return;
		}

		for (const auto &message : messages) {
			const auto view = getView(message);

			view->itemDataChanged(); // refresh reactions
			view->resizeGetHeight(width);
			if (AyuSettings::getInstance().messageShotSettings().revealSpoilers()) {
				view->revealSpoilers();
			}
		}

		struct Drawn {
			QImage image;
			QRect bounds;
			bool attachedToPrevious = false;
		};
		auto drawn = std::vector<Drawn>();
		drawn.reserve(messages.size());
		for (const auto &message : messages) {
			const auto view = getView(message);
			const auto height = view->height();
			if (height <= 0) {
				continue;
			}

			auto image = QImage(
				QSize(width, height) * ratio,
				QImage::Format_ARGB32_Premultiplied);
			image.setDevicePixelRatio(ratio);
			image.fill(Qt::transparent);

			const auto rect = QRect(0, 0, width, height);
			auto context = controller->currentChatTheme()->preparePaintContext(
				st.get(),
				rect,
				rect,
				rect,
				true);
			context.outbg = view->hasOutLayout();
			if (ownTheme) {
				context.bubblesPattern = nullptr;
				context.bubblesPatternAverage = std::nullopt;
			}

			{
				auto p = QPainter(&image);
				view->draw(p, context);

				if (view->displayFromPhoto() || message->isPost()) {
					PaintShotUserpic(
						p,
						message,
						preload->userpics,
						st::msgMargin.left(),
						height - st::msgPhotoSize,
						width,
						st::msgPhotoSize,
						context.paused);
				}
			}

			const auto bounds = ContentBounds(image);
			if (bounds.isEmpty()) {
				continue;
			}
			drawn.push_back({
				.image = std::move(image),
				.bounds = bounds,
				.attachedToPrevious = view->isAttachedToPrevious(),
			});
		}

		takingShot = false;

		if (drawn.empty()) {
			return;
		}

		auto left = drawn.front().bounds.left();
		auto right = drawn.front().bounds.right();
		for (const auto &part : drawn) {
			left = std::min(left, part.bounds.left());
			right = std::max(right, part.bounds.right());
		}
		auto parts = std::vector<RenderedPart>();
		parts.reserve(drawn.size());
		for (const auto &part : drawn) {
			auto cropped = part.image.copy(QRect(
				left,
				part.bounds.top(),
				right - left + 1,
				part.bounds.height()));
			cropped.setDevicePixelRatio(ratio);
			parts.push_back({
				.image = std::move(cropped),
				.attachedToPrevious = part.attachedToPrevious,
			});
		}

		const auto wallpaper = makeWallpaper();
		auto result = (shotStyle == 1)
			? ComposeCards(parts, wallpaper, gradientPreset)
			: ComposeClassic(parts, wallpaper, gradientPreset);
		callback(result, final);
	};

	const auto state = std::make_shared<ShotState>();
	state->box = box.get();
	state->render = render;
	state->media = preload;
	const auto weak = std::weak_ptr<ShotState>(state);
	controller->session().data().itemRemoved(
	) | rpl::filter([=](not_null<const HistoryItem*> item) {
		return std::ranges::any_of(createdViews->list, [&](const auto &pair) {
			return (pair.first.get() == item.get());
		});
	}) | rpl::on_next([=] {
		if (const auto strong = weak.lock()) {
			strong->render = nullptr;
			createdViews->list.clear();
			strong->loading.destroy();
		}
	}, state->lifetime);

	const auto userpicsLoading = [=] {
		return ranges::any_of(preload->userpics, [](const auto &entry) {
			return Ui::PeerUserpicLoading(entry.second);
		});
	};
	if (preload->documents.empty()
		&& preload->photos.empty()
		&& !userpicsLoading()) {
		FinishPreload(state);
		return;
	}
	render(false); // render immediately to give box width

	rpl::single() | rpl::then(
		controller->session().downloaderTaskFinished()
	) | rpl::filter([=] {
		for (const auto &media : preload->photos) {
			if (media->owner()->loading()) {
				return false;
			}
		}
		for (const auto &media : preload->documents) {
			const auto document = media->owner();
			if (document->thumbnailLoading()
				|| (document->sticker() && document->loading())) {
				return false;
			}
		}
		return !userpicsLoading();
	}) | rpl::take(1) | rpl::on_next(crl::guard(box, [=] {
		FinishPreload(weak.lock());
	}), state->loading);
	base::call_delayed(kPreloadTimeout, box, [=] {
		FinishPreload(state);
	});
}

namespace {

// 🥀🥀🥀

std::shared_ptr<Ui::ChatStyle> BuildShotChatStyle(
		not_null<Window::SessionController*> controller) {
	const auto &shot = AyuSettings::getInstance().messageShotSettings();
	const auto hasSavedTheme = shot.embeddedThemeType() != -1
		|| shot.cloudThemeId() != 0;
	const auto persistedPalette = getPersistedPalette();
	if (hasSavedTheme && persistedPalette) {
		return std::make_shared<Ui::ChatStyle>(persistedPalette.get());
	}
	return makeWindowChatStyle(controller);
}

template <typename ResolveMessage>
void ShowMessageShotBox(
		ResolveMessage resolveMessage,
		not_null<Window::SessionController*> controller,
		const MessageIdsList &ids,
		Fn<void()> clearSelected) {
	auto messages = std::vector<not_null<HistoryItem*>>();
	messages.reserve(ids.size());
	for (const auto item : ids) {
		if (const auto message = resolveMessage(item)) {
			messages.push_back(message);
		}
	}
	if (messages.empty()) {
		return;
	}

	const auto config = ShotConfig{
		controller,
		BuildShotChatStyle(controller),
		messages,
	};
	auto box = Box<MessageShotBox>(config);
	const auto raw = box.data();
	raw->boxClosing() | rpl::on_next([=] {
		if (raw->tookShot()) {
			clearSelected();
		}
	}, raw->lifetime());
	controller->show(std::move(box));
}

template <typename Widget, typename GetIds>
void WrapperImpl(
		not_null<Widget*> widget,
		not_null<Window::SessionController*> controller,
		GetIds getIds,
		Fn<void()> clearSelected) {
	const auto items = getIds(widget);
	if (items.empty()) {
		return;
	}

	const auto session = &widget->session();
	ShowMessageShotBox(
		[=](const auto item) { return session->data().message(item); },
		controller,
		items,
		std::move(clearSelected));
}

} // namespace

void Wrapper(
		not_null<HistoryView::ListWidget*> widget,
		Fn<void()> clearSelected) {
	WrapperImpl(
		widget,
		widget->controller(),
		[](const auto widget) { return widget->getSelectedIds(); },
		std::move(clearSelected));
}

void Wrapper(
		not_null<HistoryInner*> widget,
		not_null<Window::SessionController*> controller,
		Fn<void()> clearSelected) {
	WrapperImpl(
		widget,
		controller,
		[](const auto widget) { return widget->getSelectedItems(); },
		std::move(clearSelected));
}

void Wrapper(
		not_null<MessageHistory::InnerWidget*> widget,
		not_null<Window::SessionController*> controller,
		Fn<void()> clearSelected) {
	WrapperImpl(
		widget,
		controller,
		[](const auto widget) { return widget->getSelectedIds(); },
		std::move(clearSelected));
}

} // namespace AyuFeatures::MessageShot
