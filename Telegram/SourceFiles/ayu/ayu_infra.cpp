// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ayu_infra.h"

#include "ayu/data/ayu_database.h"
#include "ayu/features/crash/crash_keeper.h"
#include "ayu/features/translator/ayu_translator.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/utils/rc_manager.h"
#include "ayu/ayu_lang.h"
#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "ayu/ayu_worker.h"
#include "ayu/data/deleted_media.h"
#include "ayu/features/plugins/plugins_manager.h"
#include "ayu/features/remote/remote_settings.h"
#include "ayu/features/sync/sync_engine.h"
#include "lang/lang_instance.h"
#include "ui/chat/chat_style_radius.h"

#ifdef Q_OS_WIN
#include "ayu/utils/windows_utils.h"
#endif // Q_OS_WIN

namespace AyuInfra {
namespace {

void InitLang() {
	const auto id = Lang::GetInstance().id();
	const auto baseId = Lang::GetInstance().baseId();
	if (id.isEmpty()) {
		LOG(("Language is not loaded"));
		return;
	}
	AyuLanguage::init();
	AyuLanguage::currentInstance()->fetchLanguage(id, baseId);
}

void InitUiSettings() {
	const auto &settings = AyuSettings::getInstance();

	AyuUiSettings::setClassicDesign(!settings.newDesign());
	AyuUiSettings::setGlass(
		settings.glassPanels(),
		settings.glassOpacity());
	AyuUiSettings::setMonoFont(settings.monoFont());
	AyuUiSettings::setWideMultiplier(settings.wideMultiplier());
	AyuUiSettings::setMaterialSwitches(settings.materialSwitches());
	AyuUiSettings::setAvatarCorners(settings.avatarCorners());
	Ui::SetAppliedBubbleRadius(settings.messageBubbleRadius());
}

void InitDatabase() {
	AyuDatabase::initialize();
	AyuMessages::scheduleSavedMediaCleanup();
}

void InitWorker() {
	AyuWorker::initialize();
}

void InitRCManager() {
	RCManager::getInstance().start();
}

void InitTranslator() {
	Ayu::Translator::TranslateManager::init();
}

void InitIcon() {
#ifdef Q_OS_WIN
	reloadAppIconFromTaskBar(AyuAssets::loadAppIco());
#endif
}

} // namespace

void init() {
	InitLang();
	InitDatabase();
	InitUiSettings();
	InitIcon();
	InitWorker();
	InitRCManager();
	InitTranslator();
	YoruRemote::Start();
	AyuPlugins::Start();
	AyuSync::Start();
	YoruCrash::OfferLater();
}

} // namespace AyuInfra
