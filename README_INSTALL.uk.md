# Посібник зі встановлення

English: [README_INSTALL.md](README_INSTALL.md). Огляд проєкту: [README.uk.md](README.uk.md).

**У цьому репозиторії немає ігрових даних.** Потрібен ваш власний диск Castlevania: Symphony of the Night
(PlayStation, США, SLUS-00067). Збірка читає образ вашого диска і створює ігрові файли на вашому комп'ютері.
Не просіть образи дисків чи ігрові дані. Не поширюйте їх.

## Швидке встановлення (готові архіви релізу + Data Maker)

Якщо не хочете збирати з вихідного коду, завантажте архів для своєї платформи та **Data Maker** зі сторінки релізу (див. [docs/DATAMAKER.uk.md](docs/DATAMAKER.uk.md)):

- **Windows:** `sotn-reborn-0.8.346-win64.zip` + `sotn-reborn-datamaker-0.8.346-win64.zip` -> розпакуйте в окремі папки, запустіть `sotn-datamaker.exe` з вибором папки гри, потім відкрийте `sotn.exe`.
- **Linux:** `sotn-reborn-0.8.346-linux-x86_64.tar.gz` + `sotn-reborn-datamaker-0.8.346-linux-x86_64.tar.gz` -> розпакуйте обидва архіви, запустіть `./sotn-datamaker` (ціль `linux`), потім запустіть `./sotn --disk sotn-xa.cue --ini sotn.ini`.
- **Nintendo Switch 1:** `sotn-reborn-0.8.346-switch1.zip` -> покладіть `sotn-reborn-0.8.346-switch1.nro` у `/switch/sotn-native/` на SD-карті, запустіть Data Maker (на SD-карту чи по FTP) і запускайте з hbmenu із повною пам'яттю (тримайте `R`, коли відкриваєте гру).
- **Nintendo Switch 2:** `sotn-reborn-0.8.346-switch2.zip` -> покладіть `sotn-reborn-0.8.346-switch2.nro` у `/switch/sotn-native/` поруч із файлами Data Maker; не змішуйте бінарники Switch 1 і Switch 2.

Data Maker також завантажує HD-картинки й малює картинки намальованої карти замку.
Типовий HD-пакет — англійський. Для українських чи іспанських картинок виберіть відповідний пакет у Data Maker ([HD-картинки](docs/DATAMAKER.uk.md#hd-картинки)).

Нижче описано **збирання з вихідного коду** та спільні кроки після встановлення.

## 1. Що потрібно

| Що | Деталі |
|---|---|
| Обов'язковий диск | PlayStation, США, SLUS-00067. Зберігайте `.cue` та всі треки `.bin` з копії свого диска разом. |
| Додатковий диск PlayStation Portable | The Dracula X Chronicles (`.iso` або `.cso`): Європа (`ULES-00841`) додає іграбельну Марію з PlayStation Portable, назви фамільярів та іспанський мовний пакет (`lang/es/`, через `build.py` або Data Maker); США (`ULUS-10277`) та Корея (`ULKS-46155`) також підтримуються в Data Maker для видобування голосів. |
| Додатковий диск Sega Saturn | Akumajou Dracula X, Японія, T-9527G (`.bin` і `.cue`). Додає етапи Saturn, Марію зі Saturn, звуки й музику Saturn (`data/SATURN/music/SD*.ogg`), графіку вибору персонажа і Музичної зали. |
| Додаткова графіка титульного меню | Локальна тека `disks/titlemenu/` (`SOTN_TITLEMENU_ART`). Додає титульне меню у стилі Saturn і HD-графіку Музичної зали (див. [docs/MENU_JSON.md](docs/MENU_JSON.md)). У готових релізних бінарниках уже вбудована. |
| Система для збірки | Ubuntu 24.04, зокрема у WSL 2 на Windows. Перша збірка завантажує інструменти й залежності. |
| Вимоги для Windows | 64-бітна Windows 10 або 11 і відеодрайвер з OpenGL 3.3. |
| Вимоги для Linux | x86-64 Linux з OpenGL 3.3 (`glibc` 2.39 або новіший для Linux Data Maker). |
| Вимоги для Switch | Nintendo Switch 1 (`libnx`, Atmosphère + hbmenu) або Nintendo Switch 2 (`libounce`), а також SD-карта. |

Збірка з вихідного коду (`build.py`) читає файли `.cue`/`.bin` та `.iso`. **Data Maker** приймає набагато більше
форматів і архівів: див. [docs/DATAMAKER.uk.md](docs/DATAMAKER.uk.md). Образів дисків і теки `data/` тут немає; образи дисків ви надаєте самі.

## 2. Отримання коду й додавання образів

На Windows виконайте команду один раз у PowerShell від імені адміністратора.
Перезавантажте Windows, відкрийте Ubuntu 24.04 і створіть користувача Linux.

```powershell
wsl --install -d Ubuntu-24.04
```

Виконайте ці команди в Ubuntu. Зберігайте клон у домашній папці Linux, щоб збірка у WSL працювала швидше.

```sh
sudo apt update
sudo apt install git python3
git clone -c core.autocrlf=false --recurse-submodules -b switch https://github.com/rashevskyv/sotn-reborn.git ~/sotn-native
cd ~/sotn-native
```

Скопіюйте в `games/` файл CUE для PS1 і **всі** треки BIN, які він зазначає. Збережіть початкові назви файлів.
У WSL диск C: доступний у `/mnt/c/`. Наприклад, якщо копія диска PS1 лежить у `C:\Games\Disc backup`:

```sh
cp "/mnt/c/Games/Disc backup/"*.cue "/mnt/c/Games/Disc backup/"*.bin games/
```

Додаткові образи PSP і Saturn також можна скопіювати в `games/`.
Збірка визначає диски за їхнім вмістом. Якщо згодом приберете додатковий образ, почніть збірку з нового клону.
Збірка може повторно використати розпаковані файли в `disks/`.
Якщо крок збірки завершився з помилкою, відкрийте `out/build.log` і прочитайте першу помилку.

Далі виконайте кроки для Windows або Switch. Для збірки Linux чи WSL виконайте
`python3 build.py --pc-only --install-deps` і запустіть `out/pc/run.sh`.
На Windows файл `out\pc\run.bat` запускає цю збірку у WSL.

## 3. Windows

### 3a. Збірка `sotn.exe`

Працюйте в корені клону в Ubuntu. Спочатку підготуйте файли за допомогою скрипту збірки.
Пропустіть першу команду, якщо вже зібрали версію для Switch у цьому клоні.

```sh
python3 build.py --pc-only --install-deps
sudo apt install mingw-w64
```

Перша команда видобуває дані PS1 і створює потрібні файли. Вона також збирає версію Linux у `out/pc/`.
Наступні команди використовують ці файли, щоб створити нативну програму для Windows.

```sh
export PATH="$HOME/.cargo/bin:/usr/lib/go-1.24/bin:$PATH"
saturn=OFF
# Установіть saturn=ON, якщо додали образ Saturn на кроці 2.
cmake -S . -B build/win -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=tools/psyz/psyz/cmake/windows-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_STATIC_MODULES=ON -DSOTN_PC_DATA_DIR=data \
      -DENABLE_SATURN_STAGES="$saturn" -DSATURN_STAGE_AUDIO="$saturn"
cmake --build build/win
```

- CMake автоматично вмикає Марію з PlayStation Portable (`USE_PLAYER_MARIA`), коли є `disks/pspeu/PSP_GAME/USRDIR/res/ps/PSPBIN/maria.bin`, і незалежно вмикає Марію із Sega Saturn (`USE_SATURN_MARIA`), коли є `disks/saturn/MARIA.PRG` та `MARIA.CHR`. Передавайте `-DUSE_PLAYER_MARIA=OFF` або `-DUSE_SATURN_MARIA=OFF` лише якщо хочете вимкнути одну з них.
- Щоб використати власну піктограму Windows, додайте `-DSOTN_ICON=/path/to/icon.ico` до команди CMake.
- Щоб використати власні портрети, перегляньте `SOTN_CHARSEL_ART` у розділі [Збірка для ПК](README.uk.md#4-збирання-для-пк-linux), а для графіки титульного меню та Музичної зали (`SOTN_TITLEMENU_ART`) — [docs/MENU_JSON.md](docs/MENU_JSON.md).
- Збірка створює `build/win/sotn.exe` і `build/win/data/`.

### 3b. Підготовка папки Windows

Спочатку підготуйте папку встановлення в Linux. Windows потребує назву файлу XA без крапки в кінці.

```sh
stage=build/win/install
mkdir -p "$stage/data"
cp build/win/sotn.exe "$stage/"
cp -r build/win/data/. "$stage/data/"
if [ -d build/win/saturn_stitches/disks/us/ST ]; then
    cp -r build/win/saturn_stitches/disks/us/ST/. "$stage/data/ST/"
fi
if [ -f "$stage/data/SD/XA_STR1." ]; then
    mv "$stage/data/SD/XA_STR1." "$stage/data/SD/XA_STR1"
fi
```

У WSL скопіюйте підготовлені файли на диск Windows.

```sh
mkdir -p /mnt/c/Games/sotn-native
cp -r "$stage/." /mnt/c/Games/sotn-native/
```

Якщо збираєте на Linux, скопіюйте вміст `build/win/install/` на комп'ютер із Windows.

Запустіть `C:\Games\sotn-native\sotn.exe`. Під час першого запуску гра створює `sotn.ini` з типовими налаштуваннями.

```text
C:\Games\sotn-native\
|-- sotn.exe
|-- data\
|   |-- BIN\F_TITLE0.BIN
|   `-- SD\XA_STR1
|-- sotn.ini         створює гра
|-- sotn-xa.cue      гра створює його за наявності XA та відсутності CUE
|-- lang\es\         додатково: іспанський пакет (скопіюйте з out\pc\lang\es\, якщо зібрано)
|-- menu.json        додатково: власний макет меню порту
|-- music\           додатково (крок 5)
|-- voice\           додатково (крок 5)
|-- bu00\  bu10\      збереження, які створює гра
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Скопіюйте всю папку `data/`. Під час запуску гра перевіряє наявність `data/BIN/F_TITLE0.BIN`.
Для музики з диска збережіть `data/SD/XA_STR1`. Збірка з вихідного коду містить пакети HD всередині програми.

## 4. Nintendo Switch

Зберіть версію для Switch із кореня клону в Ubuntu.

```sh
python3 build.py --switch-only --install-deps
```

Скрипт установлює відсутні інструменти через `sudo`. Він використовує devkitPro з пакетами `switch-dev`,
`switch-mesa` і `switch-libdrm_nouveau`. Він завантажує форк SDL3 від devkitPro і застосовує латку для збірки.
Якщо є диск Saturn, скрипт також додає кімнати й звуки Saturn.
Команди CMake для ручної збірки й параметр `SOTN_NRO_ICON` наведені в розділі
[Збірка для Nintendo Switch](README.uk.md#5-збирання-для-nintendo-switch).

Скопіюйте **вміст** `out/sd/` у корінь SD-карти.
У Провіднику Windows відкрийте `\\wsl.localhost\Ubuntu-24.04\home\<ви>\sotn-native\out\sd\`. Скопіюйте папку `switch` на SD-карту.
Збірка з коду створює `sotn.nro`; архіви релізу містять `sotn-reborn-0.8.346-switch1.nro` (Nintendo Switch 1) і `sotn-reborn-0.8.346-switch2.nro` (Nintendo Switch 2). Зберігайте файл, що відповідає вашій консолі, і не змішуйте бінарники Switch 1 і Switch 2.

```text
/switch/sotn-native/
|-- sotn.nro (або sotn-reborn-0.8.346-switch1.nro / sotn-reborn-0.8.346-switch2.nro)
|-- data/            повна папка з даними ваших дисків
|-- sotn-xa.cue      гра перезаписує його за наявності файлу XA
|-- sotn.ini         створює гра
|-- lang/es/         додатково: іспанський пакет (копіює build.py із ULES-00841)
|-- menu.json        додатково: власний макет меню порту
|-- music/           додатково (крок 5)
|-- voice/           додатково (крок 5)
|-- bu00/  bu10/     збереження, які створює гра
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Залиште папку встановлення доступною для запису. Гра може використати `data/SD/XA_STR1` або `data/SD/XA_STR1.`.
NRO, зібраний із вихідного коду, містить пакети HD. Копіюйте результат своєї збірки, щоб зберегти файли кімнат Saturn, якщо ви їх увімкнули.
Папка для SD-карти займає близько 684 МБ із файлами PlayStation Portable і Sega Saturn, без додаткової музики й голосів. Кожна папка карти пам'яті (`bu00/` і `bu10/`) зчитує до 15 файлів, а збереження з активними читами записуються в окремі слоти з позначкою `C`.

1. Вставте SD-карту в консоль і запустіть Atmosphère.
2. Відкрийте hbmenu із повною пам'яттю: тримайте **`R`**, коли відкриваєте гру. Потім запустіть **Castlevania: SOTN**. На Nintendo Switch 2 використовуйте `.nro` для Switch 2 (`libounce`, `cmake --preset switch2`).
3. У меню порту виберіть **Вийти з гри** (або **Exit game**) і підтвердьте вихід, щоб повернутися до hbmenu.

Використовуйте файл налаштувань цього встановлення. Якщо гра одразу повертається до hbmenu,
відкрийте `/switch/sotn-native/sotn.log` і знайдіть рядок `[boot] data dir`.

## 5. Необов'язково: музика і голос

**Музика (`music/`).** Будь-який трек можна замінити власним файлом.
Покладіть файли в `music\` поруч із `sotn.exe` або в `/switch/sotn-native/music/` на SD-карті.
Перезапустіть гру й оберіть **Мова і звук → Музика → Покращена**.
Назви файлів, формати, список треків і допоміжний скрипт — у [README: Музичні файли](README.uk.md#музичні-файли).

**Голос (`voice/jp/`, `voice/psp/`).** Це кліпи `<ID>.pcm` (сирі знакові 16 біт, моно, 37800 Гц) для наборів голосів **японського** та **англійського** PlayStation Portable. **Data Maker** створює їх із дисків `ULES-00841`, `ULUS-10277` чи `ULKS-46155`; списки голосів у нього вбудовані. `build.py` (із нестисненим ISO та `ffmpeg`) потребує `manifest_voice_jp.json` і `manifest_voice_pspen.json` у `games/`. За відсутності кліпу гра відтворює англійський голос PlayStation 1.
Для Windows скопіюйте створену папку `voice/` поруч із `sotn.exe`. Шукайте її в `out/pc/` або `out/sd/switch/sotn-native/`.
Збірка Switch додає цю папку, якщо кліпи доступні.

## 6. HD-пакети текстур, графіка титульного меню та мова

HD-картинки є частиною цього репозиторію: `tools/lang/textures/{uk,en,es,common}` (PNG і пакований `.hdt`).
Збірка з вихідного коду вбудовує їх усі в програму для ПК та в NRO для Switch.
Релізна збірка (`-DSOTN_PUBLIC_BUILD=ON`) вбудовує лише `common`. Мовні пакети Data Maker записує в `data/HD/<мова>/`.
Гра спершу читає мовний пакет ізсередини програми, а потім із `data/HD/<мова>/`.

- Картинки з `uk/` показуються з українською мовою, з `en/` — з англійською та іспанською. Картинки з `common/` — з усіма мовами.
- Щоб повернути оригінальні зображення, установіть `hd_textures = 0` у `sotn.ini` або виберіть **Зображення → HD текстури** (чи **Image → HD textures**) у меню порту. Перезапустіть гру.
- Джерела пакетів описано в [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md).
- Для титульного меню у стилі Saturn і HD-графіки Музичної зали покладіть локальні файли в `disks/titlemenu/` перед збиранням (див. [docs/MENU_JSON.md](docs/MENU_JSON.md)). Без п'яти файлів титульного меню збирання проходить успішно з вимкненим титульним меню; Музична зала бере графіку з диска Saturn (`TITLE.PRG`, `TITLE.CHR`, `TITLE.MAP`) або малює прості фігури.

Мова: меню порту (L3 + R3) > **Мова і звук → Мова** (або **Налаштування → Мова** на титульному екрані), чи `language = uk`, `es` або `en` у `sotn.ini`. Зміна потребує перезапуску.
Для **іспанської** мови (`es`) скопіюйте створену теку `lang/es/` поруч із `sotn.exe` / `sotn` (або в `/switch/sotn-native/lang/es/`); `build.py` та **Data Maker** збирають її автоматично з `ULES-00841` (без маніфестів озвучення). Без `lang/es/` гра показує **англійську**.

Для **англійських субтитрів PSP-озвучення** так само скопіюйте `lang/en/`. **Data Maker** записує `lang/en/script_psp_en.bin` з будь-якого образу PSP. Без цього файла PSP-голоси звучать із текстом PS1.
Десять українських написів (вибір файла, табличка імені, HUD) потребують під час збірки файла `ps1vram_uk.bin`
з українського мода Xbox 360 у `games/`. Для ручної збірки Windows додайте `-DSOTN_LANG_MEDIA=/path/to/folder` до команди CMake.
Укажіть папку з цим файлом. Без нього написи залишаться англійською.

## 7. `sotn.ini`

- Гра сама створює `sotn.ini` поруч із програмою при першому запуску зі стандартними налаштуваннями. Створювати його не треба.
- Меню порту записує файл одразу, коли ви змінюєте налаштування. Можна редагувати його в текстовому редакторі, поки гра закрита.
- Відсутній ключ лишає стандартне значення. Рядок, що починається з `;`, — коментар.
- Повний список ключів: [README.uk.md](README.uk.md) (розділ про налаштування).

## 8. Керування

| Кнопка PS | Клавіатура | Геймпад Xbox | Геймпад Switch |
|---|---|---|---|
| Cross / Circle | `X` / `D` | A / B | B / A |
| Square / Triangle | `Z` / `S` | X / Y | Y / X |
| L1 / R1 | `Q` / `R` | LB / RB | L / R |
| L2 / R2 | `W` / `E` | LT / RT | ZL / ZR |
| Start / Select | `Return` / `Backspace` | Menu / View | + / - |
| L3 / R3 | `1` / `2` | натиск стиків | натиск стиків |
| Хрестовина | стрілки | хрестовина | хрестовина |

- **Start** на титульному екрані відкриває титульне меню (**Почати гру**, **Музична зала**, **Налаштування**), якщо в `sotn.ini` не задано `title_menu = 0` і під час збирання була графіка меню.
- **Start** під час гри за **Ріхтера**, **Марію PSP** або **Марію Saturn** відкриває список їхніх прийомів.
- **L3 + R3 (клавіатура `1` + `2`) відкриває меню порту**: екран, мова і звук, керування, поліпшення, чити (зокрема телепорт), розробка.
- L1 (L, `Q`) — кнопка кишені. З увімкненими простими закляттями (типово) предмет із кишені дає кишеня + туман; з вимкненими — сама кишеня. Лівий стик працює як хрестовина. Правий стик рухає огляд.
- `F11` або `F4`: вікно чи повний екран. `Esc` виходить із повного екрана. У вікні `Esc` закриває гру.
- Клавіші й кнопки змінюються в меню порту: **Керування → Редагувати керування** (або **Налаштування → Керування → Редагувати керування**).

## 9. Вирішення проблем

Спершу відкрийте `sotn.log` поруч із `sotn.exe` (на Switch: `/switch/sotn-native/sotn.log`). `sotn.prev.log` — попередній запуск.
Перший рядок показує версію. До звіту про помилку додайте обидва файли. Не надсилайте ігрові дані.

| Проблема | Що робити |
|---|---|
| Switch: помилка Nintendo з’являється до екрана перевірки | Програма не запустилася. Виберіть NRO для своєї консолі: hbmenu показує `(Switch 1)` або `(Switch 2)`. Скопіюйте NRO ще раз і порівняйте його розмір з файлом релізу. На Switch 1 утримуйте R під час запуску гри, щоб відкрити Homebrew Menu з повною пам’яттю. Перевірте SD-картку на помилки на ПК. |
| Switch: екран перевірки показує повідомлення | Виконайте вказівки в повідомленні. Англійський текст також є в `/switch/sotn-native/sotn.log` у рядку `[preflight]`. |
| Switch: гра не запускається | Запустіть `SOTN Check` для своєї консолі через Homebrew Menu. Надішліть `/switch/sotn-native/sotn-diag.txt` разом зі звітом про помилку. |
| Повідомлення «Game data not found: data/BIN/F_TITLE0.BIN» | Папки `data` немає або вона не там. Вона має бути поруч із програмою, з `BIN\F_TITLE0.BIN` всередині. Повторіть крок 3b або знову скопіюйте файли для Switch (крок 4). |
| `build.py` пише «no PlayStation disc» | Покладіть `.bin` і `.cue` диска SLUS-00067 у `games/`. Прочитайте рядки, які скрипт друкує про кожен файл. |
| `build.py` пише «Missing tools» | Додайте `--install-deps` до команди збірки або виконайте команди, які вивів скрипт. |
| `build.py` пише про «Windows line ends» | Склонуйте знову з `-c core.autocrlf=false`. |
| Збірка дуже повільна | Клон лежить на диску Windows. Клонуйте всередині WSL (`~/`). |
| Немає музики з диска на Windows | Немає `data\SD\XA_STR1`. Повторіть підготовку папки у WSL. Якщо старий `sotn-xa.cue` вказує на ім’я з крапкою, видаліть цей CUE. Гра створить новий. |
| Вікно не відкривається | Оновіть драйвер відео (OpenGL 3.3). Прочитайте `sotn.log`. |
| Немає HD-картинок | Установіть `hd_textures = 1` і перезапустіть гру. У релізній збірці перевірте папку `data/HD/<мова>/` для мови гри. Якщо її немає, запустіть Data Maker ще раз із цим пакетом. Знайдіть рядки `[hd]` у `sotn.log`. |
| Гра закривається на `Esc` | У вікні `Esc` закриває гру. Для повного екрана використовуйте `F11`. |
| Мова не змінилась | Потрібен перезапуск. Якщо **Іспанська** лишається англійською, перевірте, що `lang/es/` лежить поруч із програмою. |
| Linux: немає музики або голосів PlayStation 1 | Запускайте автономну збірку командою `./sotn --disk sotn-xa.cue --ini sotn.ini`. |
| Switch: одразу назад у hbmenu | Немає даних у `/switch/sotn-native/data/` або використано невідповідний `.nro` між Switch 1 (`libnx`) і Switch 2 (`libounce`). Див. `sotn.log`, рядок `[boot] data dir`. |

Стан: етапи Saturn і Марія як гравець (PSP і Saturn) — експериментальні.
