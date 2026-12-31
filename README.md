<p align="center"><img src=".github/Yoru.svg" width="560" alt="Yoru"></p>

<p align="center"><b>A night Telegram client for the desktop</b><br>Windows and Linux · <a href="https://github.com/KHXRVA/Yoru/releases/latest">Download</a> · <a href="https://t.me/YoruGram">Channel</a> · <a href="https://github.com/KHXRVA/Yoru-Android">Android</a> · <a href="https://github.com/KHXRVA/Yoru-iOS">iPhone</a> · <a href="README-RU.md">Русский</a></p>

Yoru ("night" in Japanese) is an unofficial client based on [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop) and [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) 7.6.0. Every AyuGram feature is here: ghost mode, history of deleted and edited messages, filters, local Premium. Below is what was added on top.

## Yoru on every platform

| Platform | Where |
|---|---|
| Windows and Linux | this repository, [download](https://github.com/KHXRVA/Yoru/releases/latest) |
| Android | [KHXRVA/Yoru-Android](https://github.com/KHXRVA/Yoru-Android), in development |
| iPhone | [KHXRVA/Yoru-iOS](https://github.com/KHXRVA/Yoru-iOS), in development |

## What was added

**New design (beta)**
- glass panels, menus and windows with adjustable density
- a music player for the whole window or the whole screen
- new corner notifications and lock screen
- one switch turns it off, the old look stays as it was

**Deleted messages**
- stay in the chat after a restart, together with media
- separate switches for channels and comments, per-chat exceptions
- a size limit and a storage period for media, bulk cleanup
- jump to a date when viewing deleted messages

**Turning things off**
- News, dictation, music in stories, Wallet and Money
- bot widgets: block them, run them by a button or allow specific bots

**Voice, round videos and stickers**
- voice message quality: 32, 64 or 128 kbps
- round video size 100–300% and sticker size 40–150%
- trimming a round video before sending

**Reactions**
- pinned reactions for chats and channels, custom emoji included
- "Remove my reactions" in the chat menu

**Message Shot**
- usernames instead of names, blurred avatars and names
- Classic, Cards and Code window styles, gradient backgrounds

**Copying**
- Ctrl+C: one message without a header, several as a chat log
- Ctrl+Shift+C: always with date, time and author

**Updates**
- the client finds, downloads and installs new versions by itself
- every update is signed and will not install without a valid signature

## Installation

**Windows.** Download the `windows` archive from [Releases](https://github.com/KHXRVA/Yoru/releases/latest), unpack it anywhere and run `Yoru.exe`.

**Linux.** Download the `linux` archive, unpack it and run `Yoru`.

**Moving from AyuGram.** Close AyuGram, unpack the archive into its folder and run `Yoru.exe`. Accounts, settings and saved messages are picked up. Keep the old `AyuGram.exe` if you may want to go back.

## Building

Follow the Telegram Desktop guides for [Windows](docs/building-win.md) and [Linux](docs/building-linux.md). The community edition is enabled with `-DAYU_COMMUNITY_BUILD=ON`, its author and tag are set in `Telegram/cmake/telegram_options.cmake`.

## Credits

- [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop), which Yoru is based on. You can support its authors [here](https://docs.ayugram.one/donate/)
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop), [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- [JSON for Modern C++](https://github.com/nlohmann/json), [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm)
- [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736)
- icons "Wings" (sbed) and "Beast eye" (Lorc) from [game-icons.net](https://game-icons.net), modified, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)
- [TelegramDB](https://t.me/tgdatabase)
