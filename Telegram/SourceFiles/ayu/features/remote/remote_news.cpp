// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/features/remote/remote_settings.h"
#include "core/click_handler_types.h"
#include "core/ui_integration.h"
#include "dialogs/suggestions/suggestion.h"
#include "dialogs/ui/dialogs_top_bar_suggestion_content.h"
#include "main/main_session.h"
#include "window/window_session_controller.h"

namespace Dialogs::TopBarSuggestions {
namespace {

bool Available(const Context &) {
	return YoruRemote::CurrentNews().has_value();
}

void Activate(ActivateArgs args) {
	const auto session = args.context.session.get();
	const auto content = args.context.ensureContent();
	const auto findController = args.context.findController;
	const auto show = [=] {
		const auto news = YoruRemote::CurrentNews();
		if (!news) {
			return;
		}
		const auto key = news->key;
		const auto url = news->url.startsWith(u"https://"_q)
			? news->url
			: QString();
		content->setClickedCallback([=] {
			const auto controller = findController();
			crl::on_main([=] { YoruRemote::HideNews(key); });
			if (!url.isEmpty()) {
				UrlClickHandler::Open(
					url,
					QVariant::fromValue(ClickHandlerContext{
						.sessionWindow = base::make_weak(controller),
					}));
			}
		});
		content->setHideCallback([=] {
			crl::on_main([=] { YoruRemote::HideNews(key); });
		});
		content->setContent(
			{ news->title },
			{ news->text },
			Core::TextContext({ .session = session }));
	};
	content->setRightIcon(TopBarSuggestionContent::RightIcon::Close);
	content->setLeadingWidget(nullptr);
	show();
	YoruRemote::Changes() | rpl::on_next(show, *args.lifetime);
	args.done(content, [content] { content->prepareCollapseSnapshot(); });
}

} // namespace

Spec MakeYoruNewsSpec() {
	return {
		.priority = Priority::YoruNews,
		.available = Available,
		.activate = Activate,
	};
}

} // namespace Dialogs::TopBarSuggestions
