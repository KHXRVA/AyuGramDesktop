// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/now_playing.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/media_common.h"
#include "media/player/media_player_instance.h"
#include "ui/abstract_button.h"
#include "ui/image/image.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/text/format_values.h"
#include "ui/widgets/continuous_sliders.h"
#include "styles/style_info.h"
#include "styles/style_media_player.h"
#include "styles/style_widgets.h"

#include <QtGui/QPainterPath>

namespace {

using namespace Media;
using namespace Media::Player;

constexpr auto kType = AudioMsgId::Type::Song;
constexpr auto kBlurSide = 48;
constexpr auto kShade = 0.5;
constexpr auto kSecondaryOpacity = 0.65;
constexpr auto kInactiveOpacity = 0.4;
constexpr auto kButtonOpacity = 0.85;
constexpr auto kButtonOverOpacity = 0.12;

[[nodiscard]] QColor White(float64 opacity = 1.) {
	auto result = QColor(255, 255, 255);
	result.setAlphaF(opacity);
	return result;
}

[[nodiscard]] QImage Square(const QImage &image) {
	const auto side = std::min(image.width(), image.height());
	return image.copy(
		(image.width() - side) / 2,
		(image.height() - side) / 2,
		side,
		side);
}

} // namespace

NowPlaying::NowPlaying(QWidget *parent)
: RpWidget(parent)
, _slider(Ui::CreateChild<Ui::FilledSlider>(
	this,
	st::webLookNowPlayingSlider)) {
	setupButtons();

	_slider->setChangeProgressCallback([=](float64 value) {
		if (!_seek) {
			instance()->startSeeking(kType);
		}
		_seek = value;
		update();
	});
	_slider->setChangeFinishedCallback([=](float64 value) {
		_seek = std::nullopt;
		if (_length > 0) {
			_position = crl::time(base::SafeRound(value * _length));
		}
		instance()->finishSeeking(kType, value);
		update();
	});

	instance()->trackChanged(
	) | rpl::filter([](AudioMsgId::Type type) {
		return (type == kType);
	}) | rpl::on_next([=] {
		refreshTrack();
	}, lifetime());

	instance()->playlistChanges(kType) | rpl::on_next([=] {
		update();
		_previous->update();
		_next->update();
	}, lifetime());

	instance()->updatedNotifier(
	) | rpl::on_next([=](const TrackState &state) {
		if (state.id.type() == kType) {
			refreshState(state);
		}
	}, lifetime());

	rpl::merge(
		Core::App().settings().playerRepeatModeValue() | rpl::to_empty,
		Core::App().settings().playerOrderModeValue() | rpl::to_empty
	) | rpl::on_next([=] {
		_repeat->update();
		_order->update();
	}, lifetime());

	refreshTrack();
}

NowPlaying::~NowPlaying() = default;

bool NowPlaying::available() const {
	return _track.audio() != nullptr;
}

bool NowPlaying::seeking() const {
	return _seek.has_value();
}

not_null<Ui::AbstractButton*> NowPlaying::addButton(
		int size,
		IconPaint paint,
		Fn<void()> callback) {
	const auto result = Ui::CreateChild<Ui::AbstractButton>(this);
	result->resize(size, size);
	result->setClickedCallback(std::move(callback));
	result->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(result);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		paint(p, result->rect(), result->isOver() ? 1. : 0.);
	}, result->lifetime());
	result->show();
	return result;
}

void NowPlaying::setupButtons() {
	const auto small = st::webLookNowPlayingButton;
	const auto plain = [](
			QPainter &p,
			QRect rect,
			float64 over,
			const style::icon &icon,
			float64 opacity) {
		if (over > 0.) {
			p.setBrush(White(kButtonOverOpacity * over));
			p.drawEllipse(rect);
		}
		icon.paintInCenter(p, rect, White(opacity));
	};
	_order = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto mode = Core::App().settings().playerOrderMode();
		plain(
			p,
			rect,
			over,
			((mode == OrderMode::Reverse)
				? st::mediaPlayerReverseIcon
				: st::mediaPlayerShuffleIcon),
			(mode == OrderMode::Default) ? kInactiveOpacity : 1.);
	}, [] {
		auto &settings = Core::App().settings();
		settings.setPlayerOrderMode([&] {
			switch (settings.playerOrderMode()) {
			case OrderMode::Default: return OrderMode::Shuffle;
			case OrderMode::Shuffle: return OrderMode::Reverse;
			case OrderMode::Reverse: return OrderMode::Default;
			}
			Unexpected("Order mode in NowPlaying.");
		}());
		Core::App().saveSettingsDelayed();
	});
	_previous = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto enabled = instance()->previousAvailable(kType);
		plain(
			p,
			rect,
			enabled ? over : 0.,
			st::touchBarIconPlayerPrevious,
			enabled ? kButtonOpacity : kInactiveOpacity);
	}, [] {
		instance()->previous(kType);
	});
	_play = addButton(st::webLookNowPlayingPlay, [=](
			QPainter &p,
			QRect rect,
			float64 over) {
		p.setBrush(White(over > 0. ? 1. : kButtonOpacity));
		p.drawEllipse(rect);
		(_paused
			? st::touchBarIconPlayerPlay
			: st::touchBarIconPlayerPause
		).paintInCenter(p, rect, QColor(0, 0, 0));
	}, [] {
		instance()->playPause(kType);
	});
	_next = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto enabled = instance()->nextAvailable(kType);
		plain(
			p,
			rect,
			enabled ? over : 0.,
			st::touchBarIconPlayerNext,
			enabled ? kButtonOpacity : kInactiveOpacity);
	}, [] {
		instance()->next(kType);
	});
	_repeat = addButton(small, [=](QPainter &p, QRect rect, float64 over) {
		const auto mode = Core::App().settings().playerRepeatMode();
		plain(
			p,
			rect,
			over,
			((mode == RepeatMode::One)
				? st::mediaPlayerRepeatOneIcon
				: st::mediaPlayerRepeatButton.icon),
			(mode == RepeatMode::None) ? kInactiveOpacity : 1.);
	}, [] {
		auto &settings = Core::App().settings();
		settings.setPlayerRepeatMode([&] {
			switch (settings.playerRepeatMode()) {
			case RepeatMode::None: return RepeatMode::One;
			case RepeatMode::One: return RepeatMode::All;
			case RepeatMode::All: return RepeatMode::None;
			}
			Unexpected("Repeat mode in NowPlaying.");
		}());
		Core::App().saveSettingsDelayed();
	});

	_previous->setAccessibleName(tr::lng_shortcuts_media_previous(tr::now));
	_next->setAccessibleName(tr::lng_shortcuts_media_next(tr::now));
	_play->setAccessibleName(tr::lng_shortcuts_media_play(tr::now));
	_repeat->setAccessibleName(tr::lng_schedule_repeat_label(tr::now));
	_order->setAccessibleName(tr::lng_sr_playback_order(tr::now));
}

void NowPlaying::refreshTrack() {
	const auto now = instance()->current(kType);
	const auto document = now.audio();
	if (_track == now && _view) {
		return;
	}
	_track = now;
	_view = nullptr;
	_cover = _blurred = QImage();
	_title = _performer = QString();
	if (!document) {
		update();
		return;
	}
	const auto song = document->song();
	_title = (song && !song->title.isEmpty())
		? song->title
		: document->filename();
	_performer = song ? song->performer : QString();

	_view = document->createMediaView();
	_view->thumbnailWanted(now.contextId());
	refreshCover();
	if (_cover.isNull() && document->hasThumbnail()) {
		const auto view = _view;
		document->session().downloaderTaskFinished(
		) | rpl::filter([=] {
			return (_view != view) || (view->thumbnail() != nullptr);
		}) | rpl::take(1) | rpl::on_next([=] {
			if (_view == view) {
				refreshCover();
			}
		}, lifetime());
	}
	refreshState(instance()->getState(kType));
	update();
}

void NowPlaying::refreshCover() {
	const auto image = _view ? _view->thumbnail() : nullptr;
	if (!image) {
		return;
	}
	_cover = Square(image->original());
	_blurred = Images::Blur(Images::Blur(_cover.scaled(
		kBlurSide,
		kBlurSide,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation), true), true);
	update();
}

void NowPlaying::refreshState(const TrackState &state) {
	const auto paused = !ShowPauseIcon(state.state) && !_seek;
	if (_paused != paused) {
		_paused = paused;
		_play->update();
	}
	const auto frequency = std::max(int(state.frequency), 1);
	const auto stopped = IsStoppedOrStopping(state.state);
	_position = stopped ? 0 : ((state.position * 1000) / frequency);
	_length = (state.length > 0)
		? ((state.length * 1000) / frequency)
		: (_track.audio() ? _track.audio()->duration() : 0);
	if (!_seek) {
		_slider->setValue((_length > 0)
			? std::clamp(_position / float64(_length), 0., 1.)
			: 0.);
	}
	update();
}

void NowPlaying::paintBackground(QPainter &p) {
	const auto radius = float64(st::innerDropdownRadius);
	auto path = QPainterPath();
	path.setFillRule(Qt::WindingFill);
	path.addRoundedRect(QRectF(rect()), radius, radius);
	path.addRect(QRectF(0, height() - radius, width(), radius));
	if (_blurred.isNull()) {
		auto gradient = QLinearGradient(0, 0, width(), height());
		const auto accent = st::windowBgActive->c;
		gradient.setColorAt(0., accent.darker(170));
		gradient.setColorAt(1., accent.darker(320));
		p.fillPath(path.simplified(), gradient);
		return;
	}
	auto brush = QBrush(_blurred);
	const auto scale = std::max(
		width() / float64(_blurred.width()),
		height() / float64(_blurred.height()));
	auto transform = QTransform();
	transform.translate(
		(width() - _blurred.width() * scale) / 2.,
		(height() - _blurred.height() * scale) / 2.);
	transform.scale(scale, scale);
	brush.setTransform(transform);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillPath(path.simplified(), brush);
	auto shade = QColor(0, 0, 0);
	shade.setAlphaF(kShade);
	p.fillPath(path.simplified(), shade);
}

void NowPlaying::paintCover(QPainter &p, QRect rect) {
	const auto radius = st::webLookNowPlayingCoverRadius;
	if (_cover.isNull()) {
		p.setBrush(White(kButtonOverOpacity));
		p.drawRoundedRect(rect, radius, radius);
		st::infoIconMediaAudio.paintInCenter(p, rect, White(kButtonOpacity));
		return;
	}
	auto brush = QBrush(_cover);
	auto transform = QTransform::fromTranslate(rect.x(), rect.y());
	transform.scale(
		rect.width() / float64(_cover.width()),
		rect.height() / float64(_cover.height()));
	brush.setTransform(transform);
	p.setBrush(brush);
	p.drawRoundedRect(rect, radius, radius);
}

void NowPlaying::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	paintBackground(p);

	const auto padding = st::webLookNowPlayingPadding;
	const auto cover = QRect(
		padding,
		padding,
		st::webLookNowPlayingCover,
		st::webLookNowPlayingCover);
	paintCover(p, cover);

	const auto left = cover.x() + cover.width() + padding;
	const auto available = width() - left - padding;
	const auto &titleFont = st::webLookNowPlayingTitleFont;
	const auto &nameFont = st::normalFont;
	const auto skip = st::webLookNowPlayingTextSkip;
	const auto textHeight = titleFont->height + skip + nameFont->height;
	const auto top = cover.y() + (cover.height() - textHeight) / 2;
	p.setFont(titleFont);
	p.setPen(White());
	p.drawText(left, top + titleFont->ascent, titleFont->elided(
		_title,
		available));
	p.setFont(nameFont);
	p.setPen(White(kSecondaryOpacity));
	p.drawText(
		left,
		top + titleFont->height + skip + nameFont->ascent,
		nameFont->elided(_performer, available));

	const auto position = _seek
		? crl::time(base::SafeRound(*_seek * _length))
		: _position;
	const auto &timeFont = st::webLookNowPlayingTimeFont;
	const auto timeTop = _slider->y() + _slider->height();
	const auto till = Ui::FormatDurationText(_length / 1000);
	p.setFont(timeFont);
	p.drawText(
		padding,
		timeTop + timeFont->ascent,
		Ui::FormatDurationText(position / 1000));
	p.drawText(
		width() - padding - timeFont->width(till),
		timeTop + timeFont->ascent,
		till);
}

int NowPlaying::resizeGetHeight(int newWidth) {
	const auto padding = st::webLookNowPlayingPadding;
	const auto sliderTop = padding
		+ st::webLookNowPlayingCover
		+ st::webLookNowPlayingSliderSkip;
	_slider->setGeometry(
		padding,
		sliderTop,
		newWidth - 2 * padding,
		st::webLookNowPlayingSlider.fullWidth);

	const auto play = st::webLookNowPlayingPlay;
	const auto small = st::webLookNowPlayingButton;
	const auto rowTop = sliderTop
		+ st::webLookNowPlayingSlider.fullWidth
		+ st::webLookNowPlayingTimeFont->height;
	const auto smallTop = rowTop + (play - small) / 2;
	const auto skip = st::webLookNowPlayingButtonSkip;
	const auto playLeft = (newWidth - play) / 2;
	_play->move(playLeft, rowTop);
	_previous->move(playLeft - skip - small, smallTop);
	_next->move(playLeft + play + skip, smallTop);
	_order->move(padding, smallTop);
	_repeat->move(newWidth - padding - small, smallTop);
	return rowTop + play + padding;
}
