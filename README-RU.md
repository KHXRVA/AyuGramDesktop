<p align="center"><img src=".github/Yoru.svg" width="560" alt="Yoru"></p>

<p align="center"><b>Ночной клиент Telegram для компьютера</b><br>Windows и Linux · <a href="https://github.com/KHXRVA/Yoru/releases/latest">Скачать</a> · <a href="https://t.me/YoruGram">Канал</a> · <a href="https://github.com/KHXRVA/Yoru-Android">Android</a> · <a href="https://github.com/KHXRVA/Yoru-iOS">iPhone</a> · <a href="README.md">English</a></p>

Yoru («ёру», по-японски «ночь») — неофициальный клиент на базе [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop) и [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) 7.5.4. Все функции AyuGram на месте: режим призрака, история удалённых и изменённых сообщений, фильтры, локальный Premium. Ниже то, что добавлено сверху.

## Yoru на всех платформах

| Платформа | Где найти |
|---|---|
| Windows и Linux | этот репозиторий, [скачать](https://github.com/KHXRVA/Yoru/releases/latest) |
| Android | [KHXRVA/Yoru-Android](https://github.com/KHXRVA/Yoru-Android), в разработке |
| iPhone | [KHXRVA/Yoru-iOS](https://github.com/KHXRVA/Yoru-iOS), в разработке |

## Что добавлено

**Новый дизайн (бета)**
- стеклянные панели, меню и окна, плотность стекла настраивается
- плеер на всё окно или на весь экран
- новые уведомления в углу и экран блокировки
- выключается одним переключателем, старый вид остаётся как был

**Удалённые сообщения**
- остаются в чате после перезапуска, вместе с медиа
- отдельные переключатели для каналов и комментариев, исключения по чатам
- лимит и срок хранения медиа, массовая очистка
- переход к дате при просмотре удалённых

**Отключение лишнего**
- Новости, диктовка, музыка в историях, Кошелёк и Деньги
- виджеты ботов: запрет, запуск по кнопке или разрешение отдельным ботам

**Голосовые, кружки и стикеры**
- качество голосовых: 32, 64 или 128 кбит/с
- размер кружков 100–300% и стикеров 40–150%
- обрезка кружка перед отправкой

**Реакции**
- закреплённые реакции для чатов и каналов, с кастомными эмодзи
- «Снять мои реакции» в меню чата

**Message Shot**
- юзернеймы вместо имён, размытие аватарок и имён
- стили Classic, Cards и Code window, градиентный фон

**Копирование**
- Ctrl+C: одно сообщение без подписи, несколько — как чат-лог
- Ctrl+Shift+C: всегда с датой, временем и автором

**Обновления**
- клиент сам находит новую версию, скачивает и ставит её
- каждое обновление подписано, без верной подписи не установится

## Установка

**Windows.** Скачайте архив `windows` со страницы [Releases](https://github.com/KHXRVA/Yoru/releases/latest), распакуйте в любую папку и запустите `Yoru.exe`.

**Linux.** Скачайте архив `linux`, распакуйте и запустите `Yoru`.

**Переход с AyuGram.** Закройте AyuGram, распакуйте архив в его папку и запускайте `Yoru.exe`. Аккаунты, настройки и сохранённые сообщения подхватятся. Старый `AyuGram.exe` можно оставить на случай, если захотите вернуться.

## Сборка

Следуйте руководствам Telegram Desktop для [Windows](docs/building-win.md) и [Linux](docs/building-linux.md). Общая сборка включается флагом `-DAYU_COMMUNITY_BUILD=ON`, автор и подпись задаются в `Telegram/cmake/telegram_options.cmake`.

## Благодарности

- [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop), на котором основан Yoru. Поддержать его авторов можно [здесь](https://docs.ayugram.one/donate/)
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop), [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- [JSON for Modern C++](https://github.com/nlohmann/json), [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm)
- [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736)
- иконки «Крылья» (sbed) и «Глаз зверя» (Lorc) с [game-icons.net](https://game-icons.net), изменены, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)
- [TelegramDB](https://t.me/tgdatabase)
