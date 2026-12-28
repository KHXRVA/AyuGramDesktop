// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/glass/glass_backdrop.h"

#include "core/application.h"
#include "styles/style_layers.h"
#include "ui/effects/animations.h"
#include "ayu/ui/glass/glass_lock.h"

#include "ui/ui_utility.h"
#include "ayu/ayu_ui_settings.h"
#include "ayu/ayu_settings.h"
#include "base/event_filter.h"
#include "mainwidget.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/style/style_core_palette.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"
#include "window/window_session_controller.h"
#include "styles/style_ayu_styles.h"

#include <QtGui/QPainterPath>

namespace AyuGlass {
namespace {

constexpr auto kDownscale = 8;
constexpr auto kBlurPasses = 2;
constexpr auto kPanelMinOpacity = 80;
constexpr auto kNotificationOpacity = 0.82;
constexpr auto kCoverShadeNight = 128;
constexpr auto kCoverShadeDay = 192;

std::vector<Backdrop*> Backdrops;

[[nodiscard]] Backdrop *Find(not_null<QWidget*> widget) {
	if (!Enabled()) {
		return nullptr;
	}
	for (auto i = widget.get(); i; i = i->parentWidget()) {
		if (const auto content = dynamic_cast<MainWidget*>(i)) {
			return content->glass();
		}
	}
	return nullptr;
}

[[nodiscard]] Backdrop *FindInWindow(not_null<QWidget*> widget) {
	if (!Enabled()) {
		return nullptr;
	}
	const auto window = widget->window();
	const auto i = ranges::find_if(Backdrops, [&](Backdrop *backdrop) {
		return (backdrop->content()->window() == window);
	});
	return (i != end(Backdrops)) ? *i : nullptr;
}

[[nodiscard]] QImage Blurred(QImage image) {
	const auto size = image.size();
	image = image.scaled(
		std::max(size.width() / kDownscale, 1),
		std::max(size.height() / kDownscale, 1),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	for (auto i = 0; i != kBlurPasses; ++i) {
		image = Images::Blur(std::move(image), true);
	}
	return image;
}

[[nodiscard]] QColor Tint(QColor color, int minimum) {
	const auto opacity = std::max(
		AyuSettings::getInstance().glassOpacity(),
		minimum);
	color.setAlphaF(color.alphaF() * opacity / 100.);
	return color;
}

void Paint(
		QPainter &p,
		Backdrop *backdrop,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color,
		bool panel = false) {
	const auto brush = backdrop ? backdrop->brush(widget) : QBrush();
	const auto glass = (brush.style() != Qt::NoBrush);
	const auto tint = glass
		? Tint(color, panel ? kPanelMinOpacity : 0)
		: color;
	if (radius <= 0.) {
		if (glass) {
			p.fillRect(rect, brush);
		}
		p.fillRect(rect, tint);
		return;
	}
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	if (glass) {
		p.setBrush(brush);
		p.drawRoundedRect(rect, radius, radius);
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
}

} // namespace

bool Enabled() {
	return !AyuUiSettings::isClassicDesign()
		&& AyuSettings::getInstance().glassPanels();
}

bool Under(not_null<QWidget*> widget) {
	return (Find(widget) != nullptr);
}

Backdrop::Backdrop(
	not_null<MainWidget*> content,
	not_null<Window::SessionController*> controller)
: _content(content)
, _controller(controller) {
	Backdrops.push_back(this);
	AyuUiSettings::setPanelPainter([](
			QPainter &p,
			QWidget *widget,
			QRect rect,
			int radius,
			QColor color) {
		return FillPanel(p, widget, rect, radius, color);
	});
	AyuUiSettings::setLayerCapture([](QWidget *widget) {
		if (const auto backdrop = FindInWindow(widget)) {
			backdrop->captureLayer();
		}
	});
	AyuUiSettings::setLayerShade([](QWidget *widget, double opacity) {
		if (const auto backdrop = FindInWindow(widget)) {
			backdrop->shadeLayer(widget, opacity);
		}
	});

	_content->sizeValue() | rpl::skip(1) | rpl::on_next([=] {
		_stale = true;
		updatePanels();
	}, _lifetime);

	Window::Theme::Background()->updates(
	) | rpl::on_next([=](const Window::Theme::BackgroundUpdate &) {
		invalidate();
	}, _lifetime);

	style::PaletteChanged(
	) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);

	rpl::merge(
		AyuSettings::getInstance().glassPanelsChanges() | rpl::to_empty,
		AyuSettings::getInstance().glassOpacityChanges() | rpl::to_empty
	) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);
}

Backdrop::~Backdrop() {
	Backdrops.erase(ranges::remove(Backdrops, this), end(Backdrops));
}

not_null<QWidget*> Backdrop::content() const {
	return _content;
}

void Backdrop::captureLayer() {
	_layerPixmap = QPixmap();
	if (!_content->isVisible() || _content->size().isEmpty()) {
		return;
	}
	auto image = Ui::GrabWidgetToImage(_content, QRect(), Qt::black);
	image.setDevicePixelRatio(1.);
	_layerPixmap = QPixmap::fromImage(Blurred(std::move(image)).scaled(
		_content->size(),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation));
}

void Backdrop::watch(not_null<QWidget*> widget) {
	const auto refresh = crl::guard(_content.get(), [=] {
		updateAbove();
	});
	QObject::connect(
		widget.get(),
		&QObject::destroyed,
		_content.get(),
		refresh);
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Hide || e->type() == QEvent::Show) {
			refresh();
		}
		return base::EventFilterResult::Continue;
	});
}

const QPixmap *Backdrop::blurred() const {
	return _pixmap.isNull() ? nullptr : &_pixmap;
}

void Backdrop::updateAbove() {
	if (_above) {
		_above->update();
	}
}

void Backdrop::shadeLayer(not_null<QWidget*> widget, float64 opacity) {
	if (_layer != widget.get()) {
		_layer = widget.get();
		watch(widget);
	} else if (_layerShade == opacity) {
		return;
	}
	_layerShade = opacity;
	updateAbove();
}

void Backdrop::coverLayer(not_null<QWidget*> widget) {
	_cover = widget.get();
	watch(widget);
	updateAbove();
}

bool Backdrop::paintCover(QPainter &p, not_null<QWidget*> widget) {
	if (!_cover || !_cover->isVisible() || _layerPixmap.isNull()) {
		return false;
	}
	const auto scale = widget->width() / float64(_layerPixmap.width());
	const auto part = std::min(
		int(std::ceil(widget->height() / scale)),
		_layerPixmap.height());
	p.save();
	p.translate(0, widget->height());
	p.scale(1., -1.);
	p.drawPixmap(
		widget->rect(),
		_layerPixmap,
		QRect(0, 0, _layerPixmap.width(), part));
	p.restore();
	p.fillRect(widget->rect(), QColor(0, 0, 0, Window::Theme::IsNightMode()
		? kCoverShadeNight
		: kCoverShadeDay));
	return true;
}

void Backdrop::paintAround(QPainter &p, not_null<QWidget*> widget) {
	const auto window = widget->window();
	const auto shift = _content->mapTo(window, QPoint())
		- widget->mapTo(window, QPoint());
	p.save();
	p.translate(shift);
	p.scale(-1., 1.);
	Window::SectionWidget::PaintBackground(
		p,
		_controller->currentChatTheme(),
		_content->size(),
		QRect(0, -shift.y(), widget->width(), widget->height()));
	p.restore();
}

void Backdrop::paintAbove(QPainter &p, not_null<QWidget*> widget) {
	track(widget);
	_above = widget.get();
	if (paintCover(p, widget)) {
		return;
	}
	const auto window = widget->window();
	const auto shift = _content->mapTo(window, QPoint())
		- widget->mapTo(window, QPoint());
	const auto height = widget->height();
	const auto paint = [&](QRect clip, int scale) {
		if (clip.isEmpty()) {
			return;
		}
		p.save();
		p.setClipRect(clip);
		p.translate(shift);
		p.scale(scale, -1.);
		Window::SectionWidget::PaintBackground(
			p,
			_controller->currentChatTheme(),
			_content->size(),
			QRect(0, 0, clip.width(), height));
		p.restore();
	};
	paint(QRect(0, 0, shift.x(), height), -1);
	paint(QRect(shift.x(), 0, widget->width() - shift.x(), height), 1);
	if (_layerShade > 0. && _layer && _layer->isVisible()) {
		const auto opacity = p.opacity();
		p.setOpacity(opacity * _layerShade);
		p.fillRect(widget->rect(), st::layerBg);
		p.setOpacity(opacity);
	}
}

void Backdrop::track(not_null<QWidget*> widget) {
	const auto known = [&](const QPointer<QWidget> &panel) {
		return (panel.data() == widget.get());
	};
	if (!ranges::any_of(_panels, known)) {
		_panels.push_back(QPointer<QWidget>(widget.get()));
	}
}

void Backdrop::invalidate() {
	_stale = true;
	_layerPixmap = QPixmap();
	updatePanels();
}

void Backdrop::updatePanels() {
	_panels.erase(
		ranges::remove_if(_panels, [](const QPointer<QWidget> &panel) {
			return panel.isNull();
		}),
		end(_panels));
	for (const auto &panel : _panels) {
		panel->update();
	}
	_content->update();
}

void Backdrop::prepare() {
	const auto theme = _controller->currentChatTheme();
	const auto &key = theme->background().key;
	const auto size = _content->size();
	const auto changed = (_theme != theme) || (_backgroundKey != key);
	if (!_stale && !changed && _size == size && !_pixmap.isNull()) {
		return;
	}
	if (changed) {
		const auto first = (_theme == nullptr);
		_theme = theme;
		_backgroundKey = key;
		_themeLifetime.destroy();
		theme->repaintBackgroundRequests(
		) | rpl::on_next([=] {
			invalidate();
		}, _themeLifetime);
		if (!first) {
			crl::on_main(_content.get(), [=] {
				updatePanels();
			});
		}
	}
	_stale = false;
	_size = size;
	if (size.isEmpty()) {
		_pixmap = QPixmap();
		return;
	}

	auto image = QImage(
		std::max(size.width() / kDownscale, 1),
		std::max(size.height() / kDownscale, 1),
		QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::black);
	{
		auto p = QPainter(&image);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.scale(
			image.width() / float64(size.width()),
			image.height() / float64(size.height()));
		Window::SectionWidget::PaintBackground(
			p,
			theme,
			size,
			QRect(QPoint(), size));
	}
	for (auto i = 0; i != kBlurPasses; ++i) {
		image = Images::Blur(std::move(image), true);
	}
	_pixmap = QPixmap::fromImage(image.scaled(
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation));
}

QBrush Backdrop::brush(not_null<QWidget*> widget) {
	track(widget);
	prepare();
	if (_pixmap.isNull()) {
		return QBrush();
	}
	auto result = QBrush(_pixmap);
	if (_content->isAncestorOf(widget)) {
		const auto offset = widget->mapTo(_content.get(), QPoint());
		result.setTransform(
			QTransform::fromTranslate(-offset.x(), -offset.y()));
		return result;
	}
	const auto window = widget->window();
	const auto position = widget->mapTo(window, QPoint());
	const auto origin = _content->mapTo(window, QPoint());
	const auto top = origin.y() - position.y();
	const auto stretch = window->width() / float64(_size.width());
	if (position.y() + widget->height() <= origin.y()) {
		auto mirrored = QTransform::fromTranslate(-position.x(), top);
		mirrored.scale(stretch, -1.);
		result.setTransform(mirrored);
	} else if (position.x() + widget->width() <= origin.x()) {
		auto mirrored = QTransform::fromTranslate(
			origin.x() - position.x(),
			top);
		mirrored.scale(-1., 1.);
		result.setTransform(mirrored);
	} else if (!_layerPixmap.isNull()) {
		result = QBrush(_layerPixmap);
		auto stretched = QTransform::fromTranslate(-position.x(), top);
		stretched.scale(
			window->width() / float64(_layerPixmap.width()),
			_size.height() / float64(_layerPixmap.height()));
		result.setTransform(stretched);
	} else {
		auto stretched = QTransform::fromTranslate(-position.x(), top);
		stretched.scale(stretch, 1.);
		result.setTransform(stretched);
	}
	return result;
}

void Fill(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	Paint(p, Find(widget), widget, rect, 0., color);
}

void FillRounded(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	Paint(p, Find(widget), widget, rect, radius, color);
}

void FillBar(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	if (AyuUiSettings::isClassicDesign()) {
		Fill(p, widget, rect, color);
		return;
	}
	const auto pill = st::webLookPill;
	const auto gap = 2 * st::lineWidth;
	const auto inner = rect.marginsRemoved({ pill, gap, pill, gap });
	if (inner.isEmpty()) {
		return;
	}
	const auto radius = std::min(
		inner.height() / 2,
		st::webLookComposeRadius);
	FillRounded(p, widget, inner, radius, color);
}

void FillKeyboard(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	const auto pill = st::webLookPill;
	const auto gap = 2 * st::lineWidth;
	FillRounded(
		p,
		widget,
		rect.marginsRemoved({ pill, gap, pill, gap }),
		st::webLookKeyboardRadius,
		color);
}

void FillWindow(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	Paint(p, FindInWindow(widget), widget, rect, radius, color);
}

void CoverAbove(not_null<QWidget*> widget) {
	if (const auto backdrop = FindInWindow(widget)) {
		backdrop->coverLayer(widget);
	}
}

void FillNotification(QPainter &p, QRect rect, float64 radius) {
	auto hq = PainterHighQualityEnabler(p);
	auto tint = st::notificationBg->c;
	p.setPen(Qt::NoPen);
	if (Enabled() && !Backdrops.empty()) {
		if (const auto pixmap = Backdrops.front()->blurred()) {
			auto brush = QBrush(*pixmap);
			auto transform = QTransform();
			const auto scale = std::max(
				rect.width() / float64(pixmap->width()),
				rect.height() / float64(pixmap->height()));
			transform.translate(rect.x(), rect.y());
			transform.scale(scale, scale);
			brush.setTransform(transform);
			p.setBrush(brush);
			p.drawRoundedRect(rect, radius, radius);
			tint.setAlphaF(kNotificationOpacity);
		}
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
}

bool FillBubble(QPainter &p, const QPainterPath &path) {
	const auto device = p.device();
	if (!device || device->devType() != QInternal::Widget) {
		return false;
	}
	const auto widget = static_cast<QWidget*>(device);
	const auto backdrop = Find(widget);
	auto brush = backdrop ? backdrop->brush(widget) : QBrush();
	if (brush.style() == Qt::NoBrush) {
		return false;
	}
	brush.setTransform(brush.transform() * p.transform().inverted());
	auto hq = PainterHighQualityEnabler(p);
	p.fillPath(path, brush);
	return true;
}

void Underlay(
		not_null<QWidget*> widget,
		const style::color &color,
		int skip) {
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Paint) {
			auto p = QPainter(widget.get());
			const auto inner = widget->rect().marginsRemoved(
				{ skip, 0, skip, 0 });
			const auto radius = std::min(
				inner.height() / 2,
				st::webLookComposeRadius);
			FillRounded(p, widget, inner, radius, color->c);
		}
		return base::EventFilterResult::Continue;
	});
}

bool FillPanel(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		float64 radius,
		const QColor &color) {
	const auto inside = Find(widget);
	const auto backdrop = inside ? inside : FindInWindow(widget);
	if (!backdrop) {
		return false;
	}
	Paint(p, backdrop, widget, rect, radius, color, true);
	return true;
}

bool Active(not_null<QWidget*> widget) {
	return Find(widget) || FindInWindow(widget);
}

bool ActiveOver(not_null<QWidget*> widget, const style::color &panelBg) {
	return (panelBg.get() == st::emojiPanBg.get()) && Active(widget);
}

void FillBase(
		QPainter &p,
		not_null<QWidget*> widget,
		QRect rect,
		const QColor &color) {
	if (!FillPanel(p, widget, rect, 0., color)) {
		p.fillRect(rect, color);
	}
}

void FillAround(QPainter &p, not_null<QWidget*> widget) {
	if (const auto backdrop = FindInWindow(widget)) {
		backdrop->paintAround(p, widget);
	} else {
		p.fillRect(widget->rect(), OuterColor());
	}
}

QColor OuterColor() {
	const auto bg = st::windowBg->c;
	auto h = 0.f;
	auto s = 0.f;
	auto l = 0.f;
	bg.getHslF(&h, &s, &l);
	l = (l < 0.5f) ? (l * 0.5f) : std::max(l - 0.1f, 0.f);
	return QColor::fromHslF(std::max(h, 0.f), s, l);
}

namespace {

struct TitleCover {
	QPointer<QWidget> title;
	QWidget *owner = nullptr;
	QPixmap image;
	Ui::Animations::Simple shown;
};

std::vector<QPointer<QWidget>> Titles;
std::vector<std::unique_ptr<TitleCover>> TitleCovers;

[[nodiscard]] QWidget *FindTitle(not_null<QWidget*> owner) {
	const auto window = owner->window();
	for (const auto &title : Titles) {
		if (title && title->window() == window && !title->isHidden()) {
			return title.data();
		}
	}
	return nullptr;
}

void PaintTitleCovers(QPainter &p, not_null<QWidget*> title) {
	for (const auto &cover : TitleCovers) {
		if (cover->title == title.get()) {
			p.setOpacity(cover->shown.value(cover->owner ? 1. : 0.));
			p.drawPixmap(title->rect(), cover->image);
		}
	}
	p.setOpacity(1.);
}

void AnimateTitleCover(not_null<TitleCover*> cover) {
	const auto raw = cover.get();
	const auto to = raw->owner ? 1. : 0.;
	raw->shown.start([=](float64 value) {
		if (raw->title) {
			raw->title->update();
		}
		if (!raw->owner && value == 0.) {
			crl::on_main([=] {
				TitleCovers.erase(
					ranges::remove_if(TitleCovers, [&](const auto &entry) {
						return (entry.get() == raw);
					}),
					end(TitleCovers));
			});
		}
	}, 1. - to, to, st::boxDuration);
}

} // namespace

QRect TitleGeometry(not_null<QWidget*> owner) {
	const auto title = FindTitle(owner);
	if (!title) {
		return QRect();
	}
	const auto window = owner->window();
	return QRect(
		title->mapTo(window, QPoint()) - owner->mapTo(window, QPoint()),
		title->size());
}

void CoverTitle(not_null<QWidget*> owner, QPixmap image) {
	const auto title = FindTitle(owner);
	if (!title) {
		return;
	}
	const auto i = ranges::find_if(TitleCovers, [&](const auto &entry) {
		return (entry->owner == owner.get());
	});
	if (i != end(TitleCovers)) {
		(*i)->title = title;
		(*i)->image = std::move(image);
		title->update();
		return;
	}
	TitleCovers.push_back(std::make_unique<TitleCover>());
	const auto cover = TitleCovers.back().get();
	cover->title = title;
	cover->owner = owner.get();
	cover->image = std::move(image);
	AnimateTitleCover(cover);
}

void UncoverTitle(not_null<QWidget*> owner) {
	const auto i = ranges::find_if(TitleCovers, [&](const auto &entry) {
		return (entry->owner == owner.get());
	});
	if (i == end(TitleCovers)) {
		return;
	} else if (Core::Quitting() || !(*i)->title) {
		TitleCovers.erase(i);
		return;
	}
	(*i)->owner = nullptr;
	AnimateTitleCover(i->get());
}

void ReplaceBackground(not_null<QWidget*> widget) {
	WatchLocks(widget);
	Titles.push_back(QPointer<QWidget>(widget.get()));
	base::install_event_filter(widget, [=](not_null<QEvent*> e) {
		const auto lock = (e->type() == QEvent::Paint)
			? FindLock(widget)
			: nullptr;
		if (lock) {
			auto p = QPainter(widget.get());
			lock->paintAbove(p, widget);
			return base::EventFilterResult::Cancel;
		}
		const auto backdrop = (e->type() == QEvent::Paint)
			? FindInWindow(widget)
			: nullptr;
		if (!backdrop) {
			return base::EventFilterResult::Continue;
		}
		auto p = QPainter(widget.get());
		backdrop->paintAbove(p, widget);
		PaintTitleCovers(p, widget);
		return base::EventFilterResult::Cancel;
	});
}

} // namespace AyuGlass
