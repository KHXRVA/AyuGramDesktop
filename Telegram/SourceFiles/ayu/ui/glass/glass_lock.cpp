// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/glass/glass_lock.h"

#include "ayu/ui/glass/glass_backdrop.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/style/style_core_palette.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"

namespace AyuGlass {
namespace {

constexpr auto kDownscale = 8;
constexpr auto kBlurPasses = 2;
constexpr auto kShade = 0.3;
constexpr auto kCardOpacity = 0.62;

std::vector<LockBackdrop*> Locks;
std::vector<QPointer<QWidget>> Watchers;

void UpdateWatchers() {
	Watchers.erase(
		ranges::remove_if(Watchers, [](const QPointer<QWidget> &widget) {
			return widget.isNull();
		}),
		end(Watchers));
	for (const auto &widget : Watchers) {
		widget->update();
	}
}

} // namespace

LockBackdrop::LockBackdrop(not_null<QWidget*> owner)
: _owner(owner)
, _theme(std::make_unique<Ui::ChatTheme>()) {
	Locks.push_back(this);
	refresh();

	using Update = Window::Theme::BackgroundUpdate;
	Window::Theme::Background()->updates(
	) | rpl::on_next([=](const Update &update) {
		if (update.type == Update::Type::New
			|| update.type == Update::Type::Changed) {
			refresh();
		}
	}, _lifetime);

	rpl::merge(
		_theme->repaintBackgroundRequests(),
		style::PaletteChanged()
	) | rpl::on_next([=] {
		invalidate();
	}, _lifetime);
	UpdateWatchers();
}

LockBackdrop::~LockBackdrop() {
	Locks.erase(ranges::remove(Locks, this), end(Locks));
	UpdateWatchers();
}

not_null<QWidget*> LockBackdrop::owner() const {
	return _owner;
}

void LockBackdrop::refresh() {
	const auto background = Window::Theme::Background();
	const auto &paper = background->paper();
	_theme->setBackground({
		.prepared = background->prepared(),
		.preparedForTiled = background->preparedForTiled(),
		.gradientForFill = background->gradientForFill(),
		.colorForFill = background->colorForFill(),
		.colors = paper.backgroundColors(),
		.patternOpacity = paper.patternOpacity(),
		.gradientRotation = paper.gradientRotation(),
		.isPattern = paper.isPattern(),
		.tile = background->tile(),
	});
	invalidate();
}

void LockBackdrop::invalidate() {
	_blurred = QPixmap();
	_owner->update();
	UpdateWatchers();
}

void LockBackdrop::paintWallpaper(QPainter &p, QSize size, QRect clip) {
	Window::SectionWidget::PaintBackground(p, _theme.get(), size, clip, true);
	auto shade = st::windowBg->c;
	shade.setAlphaF(kShade);
	p.fillRect(clip, shade);
}

void LockBackdrop::paint(QPainter &p, QRect clip) {
	const auto canvas = Canvas(_owner);
	p.save();
	p.translate(canvas.topLeft());
	paintWallpaper(p, canvas.size(), clip.translated(-canvas.topLeft()));
	p.restore();
}

void LockBackdrop::paintAbove(QPainter &p, not_null<QWidget*> widget) {
	const auto window = widget->window();
	const auto shift = _owner->mapTo(window, QPoint())
		- widget->mapTo(window, QPoint());
	p.save();
	p.translate(shift);
	paint(p, widget->rect().translated(-shift));
	p.restore();
}

void LockBackdrop::prepare() {
	const auto size = Canvas(_owner).size();
	if (size.isEmpty() || _blurred.size() == size) {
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
		paintWallpaper(p, size, QRect(QPoint(), size));
	}
	for (auto i = 0; i != kBlurPasses; ++i) {
		image = Images::Blur(std::move(image), true);
	}
	_blurred = QPixmap::fromImage(image.scaled(
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation));
}

void LockBackdrop::paintCard(QPainter &p, QRect rect, float64 radius) {
	prepare();
	auto hq = PainterHighQualityEnabler(p);
	auto tint = st::windowBg->c;
	p.setPen(Qt::NoPen);
	if (!_blurred.isNull()) {
		const auto shift = Canvas(_owner).topLeft();
		auto brush = QBrush(_blurred);
		brush.setTransform(QTransform::fromTranslate(shift.x(), shift.y()));
		p.setBrush(brush);
		p.drawRoundedRect(rect, radius, radius);
		tint.setAlphaF(kCardOpacity);
	}
	p.setBrush(tint);
	p.drawRoundedRect(rect, radius, radius);
}

LockBackdrop *FindLock(not_null<QWidget*> widget) {
	const auto window = widget->window();
	const auto i = ranges::find_if(Locks, [&](LockBackdrop *lock) {
		return (lock->owner()->window() == window)
			&& !lock->owner()->isHidden();
	});
	return (i != end(Locks)) ? *i : nullptr;
}

void WatchLocks(not_null<QWidget*> widget) {
	Watchers.push_back(QPointer<QWidget>(widget.get()));
}

} // namespace AyuGlass
