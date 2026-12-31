// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/avatar_corners_preview.h"

#include "ayu/ayu_build.h"
#include "ayu/ui/ayu_userpic.h"
#include "ayu/ui/glass/glass_backdrop.h"
#include "ui/effects/ripple_animation.h"
#include "ui/painter.h"

#include "styles/style_dialogs.h"
#include "styles/style_settings.h"

#include <QtGui/QDesktopServices>

namespace {

const auto kName = u"Yoru"_q;
const auto kMessageText = u"Better late than never"_q;

} // namespace

AvatarCornersPreview::AvatarCornersPreview(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: RpWidget(parent) {
	const auto &row = st::defaultDialogRow;
	const auto side = row.photoSize * style::DevicePixelRatio();
	_userpic = QImage(u":/gui/art/ayu/blades/avatar.png"_q).scaled(
		side,
		side,
		Qt::KeepAspectRatio,
		Qt::SmoothTransformation);
	setFixedHeight(row.height);
	setCursor(Qt::PointingHandCursor);
}

void AvatarCornersPreview::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);

	const auto &row = st::defaultDialogRow;
	const auto photoSize = row.photoSize;
	const auto xShift = st::settingsButtonNoIcon.padding.left()
		- row.padding.left();
	const auto userpicX = row.padding.left() + xShift;
	const auto userpicY = (height() - photoSize) / 2;

	if (!AyuGlass::Active(this)) {
		p.fillRect(rect(), st::windowBg);
	}

	if (_ripple) {
		_ripple->paint(p, 0, 0, width());
		if (_ripple->empty()) {
			_ripple.reset();
		}
	}

	{
		auto hq = PainterHighQualityEnabler(p);
		auto brush = QBrush(_userpic);
		const auto ratio = 1. / style::DevicePixelRatio();
		brush.setTransform(
			QTransform::fromTranslate(userpicX, userpicY).scale(ratio, ratio));
		p.setPen(Qt::NoPen);
		p.setBrush(brush);
		AyuUserpic::PaintShape(p, userpicX, userpicY, photoSize);
		p.setBrush(Qt::NoBrush);
	}

	p.setPen(st::dialogsNameFg);
	p.setFont(st::semiboldFont);
	p.drawText(
		row.nameLeft + xShift,
		row.nameTop + st::semiboldFont->ascent,
		kName);

	p.setPen(st::dialogsTextFg);
	p.setFont(st::dialogsTextFont);
	p.drawText(
		row.textLeft + xShift,
		row.textTop + st::dialogsTextFont->ascent,
		kMessageText);
}

void AvatarCornersPreview::mousePressEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton) {
		if (!_ripple) {
			auto mask = Ui::RippleAnimation::RectMask(size());
			_ripple = std::make_unique<Ui::RippleAnimation>(
				st::defaultRippleAnimation,
				std::move(mask),
				[=] { update(); });
		}
		_ripple->add(e->pos());
	}
}

void AvatarCornersPreview::mouseReleaseEvent(QMouseEvent *e) {
	if (_ripple) {
		_ripple->lastStop();
	}
	if (e->button() == Qt::LeftButton && rect().contains(e->pos())) {
		QDesktopServices::openUrl(AyuBuild::ProjectLink());
	}
}
