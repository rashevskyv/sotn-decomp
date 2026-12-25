# sotn-native

Нативний порт Castlevania: Symphony of the Night для **Windows**, **Linux**, **Nintendo Switch 1** і **Nintendo Switch 2**.
Його зібрано з декомпіляції [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp). Він працює на
[psyz](https://github.com/Xeeynamo/psyz) — PlayStation SDK для сучасних систем.
Порт додає вміст із версій для Sega Saturn і PSP, а також український та іспанський переклади.

Поточний реліз: **v0.8.265**. English: [README.md](README.md). README оригінального проєкту: [README.upstream.md](README.upstream.md).

**У цьому репозиторії та в архівах релізу немає даних гри.** Потрібні ваші власні, легально придбані диски.
Інструмент на вашому комп'ютері створює з них файли гри.

## Що працює

- **Платформи:** Windows і Linux (x86-64, OpenGL 3.3), Nintendo Switch 1 (`libnx`) і Nintendo Switch 2 (`libounce`). Кожна має власний архів релізу. Не змішуйте дві програми для Switch.
- **Екран і керування:** широкий вигляд (автоматичний або вибраний формат) із цілим масштабом, меню порту з папками, значки кнопок, HD-вібрація, стереопанорама за шириною екрана, **Музична зала** на 45 треків із титульного меню у стилі Saturn (**Почати гру**, **Тест звуку**, **Налаштування**).
- **Вміст Saturn** (потрібен ваш диск Saturn): екран вибору персонажа Saturn, музика й звуки Saturn, Підземний сад, Проклята в'язниця, їхні обернені версії та шоста кімната телепорту. Експериментально: ворогів і босів перенесено вручну, вони можуть відрізнятися від гри на Saturn.
- **Марія як гравець** (версії PSP і Saturn, кожна зі своїми прийомами) та **бій із босом Марією PSP** за Алукарда в центрі замку. Експериментально.
- **Додатково:** кутова мінікарта, сортування спорядження, закляття Saturn «Захист лісу», набори балансу (**Port**, **PS1**, **Saturn**, **Custom**), імена фамільярів із PSP, повна карта з масштабом (1x–3x) і прокручуванням, мальовані вигляди карти замку, меню **Game Over** із повтором, музика області, що триває в кімнатах збереження та на паузі, власний макет меню (`menu.json`) з [веб-редактором](docs/MENU_JSON.md).
- **Власна музика:** замініть будь-який трек файлом. Виберіть **Музика** → **Покращена** ([docs/MUSIC.uk.md](docs/MUSIC.uk.md)). Замінна музика на консолях ще не підтверджена.
- **Мови:** англійська, українська та іспанська ([docs/LANGUAGES.uk.md](docs/LANGUAGES.uk.md)). Набори голосів: англійський PS1, японський і англійський PSP ([docs/AUDIO_VOICES.uk.md](docs/AUDIO_VOICES.uk.md)).
- **Інструменти для тестів:** чити з трьома станами та окремі збереження `C`, списки телепортів і босів, редактор тайлів. Можливі помилки. Більшість перевірок гри поки ручні.

## Що потрібно

| Диск | Потрібен | Що додає |
|---|---|---|
| PlayStation, США (`SLUS-00067`) | Так | Усю гру, музику PS1 й англійські голоси. |
| Sega Saturn, Японія (`T-9527G`, без змін) | Ні | Вміст Saturn, описаний вище. |
| PSP, *Castlevania: The Dracula X Chronicles*, Європа (`ULES-00841`) | Ні | Марію PSP як гравця та її бойовий голос, імена фамільярів PSP, іспанський мовний пакет. З диском США (`ULUS-10277`) або Кореї (`ULKS-46155`): японські й англійські PSP голосові кліпи. |

Український переклад, а також графіка титульного меню й Музичної зали вбудовані в кожну програму гри.

**HD-картинки.** Збірка з вихідного коду містить усі HD-пакети всередині програми. Релізна збірка містить лише пакет `common`.
Data Maker завантажує мовні пакети з цього репозиторію: типово англійський, а український чи іспанський, якщо ви їх виберете.
Без інтернету гра показує там оригінальні картинки, а пакети можна додати пізніше. Докладно: [docs/DATAMAKER.uk.md](docs/DATAMAKER.uk.md#hd-картинки).

**Намальована карта замку.** Data Maker малює картинки її кімнат з вашого диска PS1. Диск Saturn додає кімнати Saturn.

Реліз v0.8.265 старіший за ці зміни: його програми містять усі HD-пакети.
Без необов'язкових дисків гра працює без цього вмісту.

## Швидкий старт (грати з релізу)

1. Прочитайте **[посібник гравця](https://customfw.xyz/sotn-decomp/)**. Потім виконайте [README_INSTALL.uk.md](README_INSTALL.uk.md) (є [англійською](README_INSTALL.md)): крок за кроком для кожної платформи.
2. Завантажте архів гри для своєї платформи та **Data Maker** зі сторінки релізів.
3. Запустіть Data Maker на своїх дисках. Він створить теку `data/` (і за бажання завантажить її на Switch через FTP).
4. Запустіть гру. На Windows і Linux — `sotn.exe` або `sotn`. На Switch — з меню homebrew. Натисніть `L3` + `R3` (або `1` + `2` на клавіатурі) для меню порту.

## Data Maker

Data Maker (`sotn-datamaker`, Windows і Linux) готує дані PS1, вміст і музику Saturn, іспанський пакет, голосові кліпи PSP, картинки карти, HD-пакети та завантаження на Switch.
Під час збирання інтернет потрібен лише для HD-пакетів.
Він визначає диск за вмістом, тому підійде будь-яка назва файлу. Підтримувані формати:

- `.cue` із доріжками `.bin` або `.iso`, один сирий `.bin` або `.iso`, звичайний `.iso`
- `.cso`, `.zso`, `.chd`, `.pbp` (створений конвертером PS1 у PSP), `.ecm`
- `.img` із `.ccd`, `.mdf` із `.mds`, `.nrg`, `.cdi`
- архіви `.zip`, `.7z` і `.rar`, що містять один диск в одному з форматів вище

Не кожен формат підходить для кожної консолі: див. таблицю в [docs/DATAMAKER.uk.md](docs/DATAMAKER.uk.md) ([English](docs/DATAMAKER.md)).
**ШІ-агенти:** `sotn-datamaker --mcp` запускає Data Maker як сервер MCP. Агент може знайти ваші диски, перевірити їх, створити теку гри та завантажити її на Switch.

## Збирання з коду

Розробники можуть зібрати гру з коду. Кроки для Linux, Windows і Switch — у [docs/BUILD.uk.md](docs/BUILD.uk.md).
Коротко: клонуйте гілку `switch` разом із підмодулями, покладіть диски в `games/`, потім запустіть `python3 build.py` (Windows: двічі клацніть `build.bat`; потрібен WSL 2).

```sh
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
```

## Документи

| Документ | Що в ньому |
|---|---|
| [docs/BUILD.uk.md](docs/BUILD.uk.md) | `build.py`, інструменти, ручна збірка для Linux, Windows і Switch, встановлення на Switch |
| [docs/DATAMAKER.uk.md](docs/DATAMAKER.uk.md) | Data Maker: формати, кроки, командний рядок, FTP, MCP |
| [docs/SETTINGS.uk.md](docs/SETTINGS.uk.md), [docs/INI.md](docs/INI.md) | Як працюють налаштування; усі ключі `sotn.ini` (англійською) |
| [docs/MUSIC.uk.md](docs/MUSIC.uk.md) | Замінна музика: назви файлів, довжини, `loops.txt`, таблиці треків |
| [docs/AUDIO_VOICES.uk.md](docs/AUDIO_VOICES.uk.md) | Набори голосів, звуки Saturn |
| [docs/LANGUAGES.uk.md](docs/LANGUAGES.uk.md) | Українські та іспанські пакети |
| [docs/MENU_JSON.md](docs/MENU_JSON.md) | Макет меню, графіка титульного меню й Музичної зали (англійською) |
| [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md), [docs/FONTS.md](docs/FONTS.md) | Звідки беруться дані гри; шрифти та їхні ліцензії (англійською) |
| [docs/TESTING.md](docs/TESTING.md) | Перевірки і список перевірок релізу (англійською; `python3 tools/test/run.py offline` не потребує даних гри) |

## Подяки

- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp): Luciano Ciccariello (Xeeynamo) і всі учасники. Інструменти, яким вони дякують, — у [README.upstream.md](README.upstream.md).
- [psyz](https://github.com/Xeeynamo/psyz) від Xeeynamo (MIT), з SDL (libsdl.org) і cimgui.
- Шейдери екрана з [libretro glsl-shaders](https://github.com/libretro/glsl-shaders) (`tools/psyz/psyz/src/platform/screen_shaders.h`): scanlines-sine-abs від RiskyJumps і lcd3x від Gigaherz (public domain), zfast_crt від Greg Hogan і crt-geom від cgwg, Themaister та DOLLS (GPL-2.0-or-later), crt-easymode від EasyMode (GPL).
- sotn-vita від artesanalintelligence: шаблони даних для ПК (`tools/pcdata`), підключення босів і схема статичних модулів psyz.
- [sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) (AGPL-3.0): етапи Saturn, екран вибору персонажа, правила балансу Saturn (`src/pc/saturn_balance.c`), завантажувач зброї (`src/saturn_assets/`) і виправлення роздрібних помилок C182 перенесено з його перекладу коду Saturn.
- devkitPro і його форк SDL для Switch.
- [saturn-sound-player](https://github.com/sozud/saturn-sound-player) (MIT) з [Ymir](https://github.com/StrikerX3/Ymir) (GPL-3.0, `tools/saturn/sound-player`): офлайн-рендерер секвенсованих звукових ефектів Saturn (`saturn-sfx`).
- [jsmn](https://github.com/zserge/jsmn) від Serge Zaitsev (MIT, `src/pc/jsmn.h`): JSON-парсер для `menu.json`.
- [dr_mp3](https://github.com/mackron/dr_libs) v0.7.5 і dr_flac v0.13.5 від David Reid (public domain або MIT-0, `src/pc/dr_mp3.h`, `src/pc/dr_flac.h`, коміт dr_libs 7f032b9): декодери музичних файлів.
- [stb_vorbis](https://github.com/nothings/stb) v1.25 від Sean Barrett (public domain або MIT, `src/pc/stb_vorbis.c`): декодер музики Ogg Vorbis.
- [vorbis_rs](https://github.com/ComunidadAylas/vorbis-rs) від Alejandro González з aoTuV libvorbis і libogg (BSD-3-Clause, у `tools/saturn/assets`): кодувальник музики Saturn.
- [Alegreya Sans](https://github.com/huertatipografica/Alegreya-Sans) від The Alegreya Sans Project Authors (SIL Open Font License 1.1, `tools/lang/fonts/OFL-AlegreyaSans.txt`).
- FFmpeg (LGPL-2.1) у Data Maker.
- Picoripi: інструмент українського перекладу.

Castlevania і Symphony of the Night — торгові марки Konami. Проєкт не пов'язаний із Konami.

## Ліцензія

GNU Affero General Public License v3 (див. [LICENSE](LICENSE)), як і sotn-decomp.
Підмодулі, вбудовані інструменти та шрифти мають власні ліцензії.
