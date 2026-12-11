# sotn-native

Нативний порт Castlevania: Symphony of the Night для ПК (Linux, Windows), Nintendo Switch 1 і Nintendo Switch 2.
Його зібрано з декомпіляції [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp).
Він працює на [psyz](https://github.com/Xeeynamo/psyz) — PlayStation SDK для сучасних систем.
Порт додає вміст із версій для Sega Saturn і PSP, а також український та іспанський переклади.

English: [README.md](README.md). README оригінального проєкту: [README.upstream.md](README.upstream.md).

**Посібник зі встановлення:** [README_INSTALL.uk.md](README_INSTALL.uk.md) (крок за кроком для Windows, Linux, Nintendo Switch 1 і Nintendo Switch 2;
[англійською](README_INSTALL.md)). HD-пакети картинок для української, англійської та спільної графіки лежать у
`tools/lang/textures/`. Збірка вбудовує їх у `sotn`, `sotn.exe` та в NRO.
Вона не створює теку `data/textures/`.

**У цьому репозиторії немає даних гри.** Потрібні ваші власні, легально придбані диски.
Збирання читає їх із вашого диска і створює файли гри на вашому комп'ютері.

## Швидкий старт

**Хочете просто грати без збирання коду?** Використайте [Data Maker](docs/DATAMAKER.uk.md) ([англійською](docs/DATAMAKER.md)): завантажте архів релізу для своєї системи (Windows, Linux або Switch) та Data Maker, виберіть образ диска й підготуйте файли гри.

1. Отримайте код. Клонуйте його в Linux або у WSL 2 (див. «Windows» нижче):

   ```sh
   git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
   cd sotn-native
   ```

2. Розпакуйте архіви й покладіть образи дисків у `games/` цього клону.
   Тримайте кожен `.cue` поруч із його доріжками `.bin`. Збирання визначає диски за вмістом.
3. Запустіть збирання:
   - Windows: двічі клацніть `build.bat`. Він запускає збирання у WSL і наприкінці відкриває `out\`.
   - Linux або WSL. Для ПК і Switch виконайте `python3 build.py`.
     Для збірки лише під Linux виконайте `python3 build.py --pc-only`.

| Образ у `games/` | Файли | Що додає |
|---|---|---|
| PlayStation, США (SLUS-00067) | `.bin` (і `.cue`) | Гру. Обов'язковий. |
| PSP, Castlevania: The Dracula X Chronicles, Європа (ULES-00841) | `.iso` або `.cso` | Марію з PSP як ігрового персонажа, її бойові репліки, імена фамільярів із PSP та іспанський мовний пакет. |
| Sega Saturn, Японія (T-9527G) | `.bin` (і `.cue`) | Етапи Saturn, Марію зі Saturn, звуки й музику Saturn, графіку вибору персонажа і Музичної зали. |
| `ps1vram_uk.bin` з українського мода для Xbox 360 | Сам файл | Десять українських написів: вибір файлу, табличка імені, HUD. Необов'язковий. |

Типове збирання створює обидві папки.

| Папка | Що з нею робити |
|---|---|
| `out/sd/` | Скопіюйте її вміст у корінь SD-картки. У ній `switch/sotn-native/` із `sotn.nro` і даними гри. |
| `out/pc/` | Збірка для ПК. Запуск: `out/pc/run.sh` (Linux) або `out\pc\run.bat` (Windows). |

Більше про збирання:

- Якщо інструмента немає, збирання зупиняється. Воно виводить команду, яка його встановлює.
  `python3 build.py --install-deps` виконує ці команди через `sudo` (apt і pacman від devkitPro).
- Параметри `--pc-only` і `--switch-only` збирають одну версію.
  Параметр `--clean` очищає `out/` і `build/auto/`. Розпаковані дані залишаються в `disks/`.
- Повторне збирання використовує готові дані й скомпільовані файли, якщо вхідні файли й параметри збігаються.
- Журнал — `out/build.log`. Після помилки збирання називає крок, на якому вона сталася.
- Перше збирання завантажує модулі Go, пакети Rust і форк SDL від devkitPro. Потрібен інтернет.
- Збирання створює український пакет із цього репозиторію і диска US.
  Десяти написам ще потрібен `ps1vram_uk.bin` (див. «Українська мова»). Без нього вони лишаються англійською.
- В `out/sd/` немає `sotn.ini`. Гра записує його під час першого запуску. Скопійований файл замінив би ваші налаштування.
- Файли гри в `out/` — жорсткі посилання на файли в `build/auto/`. Вони займають місце на диску лише один раз.
- Якщо в `games/` є `ULES-00841`, `build.py` також збирає `lang/es/` для іспанської мови. Якщо є образ PSP та обидва маніфести озвучення (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) у `games/`, збирання видобуває `voice/jp/` і `voice/psp/`.
- Для меню титульного екрана у стилі Saturn і необов'язкової HD-графіки Музичної зали покладіть локальні файли графіки в `disks/titlemenu/` перед збиранням (див. [docs/MENU_JSON.md](docs/MENU_JSON.md)). Без п'яти файлів титульного меню START відкриває вибір файлу.

### Windows

`build.py` і `build.bat` створюють збірку для Linux. Вона працює у WSL 2, а WSLg показує її вікно.
Є й нативна збірка для Windows (`sotn.exe`). Це ручна збірка MinGW, див. «Збирання для Windows» нижче.
`build.bat` потребує WSL 2 з Ubuntu. Якщо його немає, `build.bat` виводить команду встановлення (`wsl --install -d Ubuntu-24.04`).

Клонуйте репозиторій усередині WSL, наприклад у `\\wsl.localhost\Ubuntu-24.04\home\<користувач>\`.
Клон на диску Windows (`C:\`, `D:\`) теж працює, але збирання там значно повільніше.
Якщо клонуєте через Git for Windows, вимкніть заміну кінців рядків: `git clone -c core.autocrlf=false ...`.

## Що працює

| Частина | Стан |
|---|---|
| Збірка для ПК (Linux, x86-64) з PS1 US | Працює. Основна платформа для перевірки коду. |
| Збірка для ПК (Windows, x86-64), MinGW, один `sotn.exe` | Працює. Ручна збірка (див. «Збирання для Windows»). |
| NRO для Nintendo Switch 1 (homebrew, `libnx`) | Працює. Перевірено на одній консолі. |
| NRO для Nintendo Switch 2 (homebrew, `libounce`) | Збирається через `cmake --preset switch2` і постачається в релізах як `sotn-<version>-switch2.nro`. |
| Широкий вигляд (авто чи вибраний формат) з цілим масштабом, меню порту з папками, значки кнопок, вібрація (ПК і Switch) | Працює. |
| Меню на титульному екрані та Музична зала (45 треків PlayStation 1 і Sega Saturn) | Працює. Титульне меню потребує `disks/titlemenu/` під час збирання; Музична зала бере графіку з `disks/titlemenu/`, диска Saturn або малює прості фігури. |
| Етапи Saturn: Підземний сад, Проклята в'язниця, їхні обернені версії та шоста кімната телепорту; зшиті кімнати | Експериментально. Ворогів і босів перенесено вручну, вони можуть відрізнятися від гри на Saturn. |
| Екран вибору персонажа з Saturn | Працює. Для графіки потрібен диск Saturn. |
| Марія як гравець (з версії PSP) | Експериментально. |
| Марія як гравець (з версії Saturn, зі своїми прийомами) | Експериментально. Щоб увімкнути її, достатньо диска Saturn. |
| Імена фамільярів із PlayStation Portable, дві японські картки фамільярів | Працює (картки — опція). |
| Набори голосів (японський і англійський PlayStation Portable) | Працює, але див. «Набори голосів»: лише з цього репозиторію їх поки не зробити. |
| Українська мова | Працює. Без `ps1vram_uk.bin` десять написів лишаються англійською (див. «Українська мова»). |
| Іспанська мова | Працює. Збирається через `build.py` або Data Maker з європейського диска PlayStation Portable (`ULES-00841`) у теку `lang/es/` поруч із грою. |
| Кутова мінікарта, сортування спорядження, закляття «Захист лісу», набори балансу Saturn/PS1 | Працює. |
| Власний макет меню (`menu.json`) і веб-редактор меню (`tools/menu_editor/menu_editor.html`) | Працює. |
| Чити (вимк, увімк або на сеанс; окремі збереження `C`), список і мапа телепорту, список босів (бій із переможеним босом ще раз), сторінка редактора тайлів (порт 8080, без пароля) | Інструменти для тестів. |

Офлайн-перевірки: `python3 tools/test/run.py offline` (дані гри не потрібні).
Перевірки з грою і перевірки релізу: див. [docs/TESTING.md](docs/TESTING.md). Більшість перевірок гри поки ручні. Можливі помилки.

Інші документи (англійською):

- [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md): звідки береться кожна частина даних гри. У git немає нічого пропрієтарного.
- [docs/FONTS.md](docs/FONTS.md): кожен шрифт, де він використаний, його ліцензія.
- [docs/INI.md](docs/INI.md): усі ключі та типові значення `sotn.ini`.
- [docs/MENU_JSON.md](docs/MENU_JSON.md): макет `menu.json`, графіка титульного меню та Музичної зали.
- [docs/TESTING.md](docs/TESTING.md): перевірки і список перевірок релізу.

## Що потрібно

### Диски

Для `build.py` покладіть образи в `games/`. Для ручного збирання нижче використовуйте `disks/`.
У таблиці вказано назви версій у sotn-decomp.

| Диск | Назва в sotn-decomp | Обов'язковий | Що додає |
|---|---|---|---|
| PlayStation, США (SLUS-00067) | `us` | Так | Усю гру. |
| PSP, Castlevania: The Dracula X Chronicles, Європа (ULES-00841) | `pspeu` | Ні | Марію як гравця, її голос, імена фамільярів, іспанський пакет (`lang/es/`). |
| Sega Saturn, Японія (T-9527G) | `saturn` | Ні | Етапи Saturn, Марію зі Saturn, звуки й музику Saturn, графіку вибору персонажа та Музичної зали. |

`build.py` перевіряє ідентифікатори дисків. Ручне збирання використовує розпаковані файли.

### Інструменти (Debian або Ubuntu, також у WSL 2)

- Пакети оригінального проєкту: `sudo apt install $(cat tools/requirements-debian.txt)`.
- CMake 3.28 або новіший, Ninja, компілятор C і C++ (GCC або Clang).
- Rust (`rustup`, стабільний `cargo`). Потрібен для будь-якого збирання.
- Go 1.24 або новіший. Потрібен для будь-якого збирання (інструменти для дисків і ресурсів написано на Go).
  Перевірте `command -v go`, `go version` і `cargo --version`.
  Якщо команди немає, додайте її теку до `PATH` перед розпакуванням.
  Інакше розпакування падає з `go: command not found`.
- `xxd` (голос Марії), `7z` (PSP), `bchunk` (Saturn), `ffmpeg` з декодером ATRAC3plus (набори голосів).
- Python 3 з Pillow (з FreeType і libraqm), PyYAML і numpy:
  `sudo apt install python3-pil python3-yaml python3-numpy libraqm0`.
  Перевірка: `python3 -c "from PIL import features; print(features.check('freetype2'), features.check('raqm'))"` виводить `True True`.
- Для збирання під Linux: пакети розробки X11 або Wayland, потрібні SDL3
  (див. документацію SDL3; SDL збирається з `tools/psyz/external/SDL`).

Для збирання під Switch також потрібно:

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) з `switch-dev`, `switch-mesa` і `switch-libdrm_nouveau`
  (`sudo dkp-pacman -S switch-dev switch-mesa switch-libdrm_nouveau`).
- Форк SDL3 від devkitPro, гілка `switch-sdl-3.4`, з латкою з цього репозиторію:

  Перед `git am` налаштуйте ім'я та пошту Git. Використовуйте `~/SDL-switch` в обох командах.

  ```sh
  git clone -b switch-sdl-3.4 https://github.com/devkitPro/SDL.git ~/SDL-switch
  git -C ~/SDL-switch am "$PWD/tools/sdl-switch/0001-switch-SetWindowSize-uses-the-pending-size.patch"
  ```

  Другу команду запускайте з кореня цього репозиторію.

## Як усе поєднано

```mermaid
flowchart LR
    subgraph discs[Ваші диски]
        PS1[PS1 US<br>sotn.us.cue + .bin]
        PSP[PSP EU<br>sotn.pspeu.iso]
        SAT[Saturn JP<br>sotn.saturn.cue + .bin]
    end
    PS1 -->|make extract_disk| US[disks/us]
    PSP -->|make extract_disk VERSION=pspeu| PSPD[disks/pspeu]
    SAT -->|make extract-disk VERSION=saturn| SATD[disks/saturn]
    US -->|make extract| ASSETS[assets/]
    US & ASSETS & PSPD & SATD --> CMAKE[Збирання CMake<br>pcdata, Марія, етапи Saturn, український пакет]
    CMAKE --> PC[build/pc/sotn<br>+ build/pc/data]
    CMAKE --> NRO[build/switch/sotn.nro<br>+ build/switch/data]
    NRO -->|копіювати на SD-картку| SD[/switch/sotn-native/]
```

## Збирання вручну

Це ті кроки, які `build.py` робить за вас.

### 1. Отримайте код

```sh
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
cd sotn-native
```

### 2. Покладіть диски в `disks/`

- PS1: файл `.cue` і його доріжки `.bin`. Перейменуйте cue-файл на `disks/sotn.us.cue`.
  Рядки `FILE` у cue мають вказувати на файли `.bin` (відносно `disks/`).
- PSP: `disks/sotn.pspeu.iso`. Якщо розпаковані файли вже є, скопіюйте теку
  `PSP_GAME` у `disks/pspeu/PSP_GAME/`. Збірці потрібні
  `PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin`, `PSP_GAME/USRDIR/res/ps/PSPBIN/maria.bin`
  та `PSP_GAME/USRDIR/res/ps/snd_e/SE/sd_mar2.spk`.
- Saturn: `disks/sotn.saturn.bin` і `disks/sotn.saturn.cue`. Якщо розпаковані файли
  вже є, скопіюйте їх у `disks/saturn/`. Збірка читає звідти `TITLE.*`,
  `0.BIN`, `GAME.PRG`, `LOAD.MAP`, `RLOAD.MAP`, `SUB_DISP.MAP`, `STAGE_*`, `RSTAGE*`, `WARP.*`,
  `MARIA.*`, `MAR_W.CHR`, `WEAPON0.*`, `ALUCARD.PRG`, `ALC_W.CHR`,
  `SD/*.PCM` і `SD/*.CRT`.
  Пропустіть команду розпакування образу платформи, якщо скопіювали її розпаковану теку.

### 3. Розпакуйте диски

```sh
make extract_disk                       # PS1 -> disks/us
make extract_disk VERSION=pspeu         # PSP -> disks/pspeu (необов'язково)
make extract-disk VERSION=saturn        # Saturn -> disks/saturn (необов'язково)
make python-dependencies                # Python-інструменти sotn-decomp, у .venv
make extract                            # ресурси PS1 -> assets/
make build_assets                       # assets -> src/**/gen/ (файли C, не в git)
```

З образу PSP потрібні лише ці файли:
`PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin`, `maria.bin` і `res/ps/snd_e/SE/sd_mar2.spk`.

### 4. Збирання для ПК (Linux)

```sh
cmake -S . -B build/pc -G Ninja -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/pc
```

- Приберіть `-DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON`, якщо файлів Saturn немає.
  Для звуку потрібен підмодуль `tools/saturn/sound-player`
  (`git submodule update --init --recursive tools/saturn/sound-player`).
- Використовуйте нову теку `build/`, коли додаєте або прибираєте диск. Стара тека
  лишає файли, зроблені з попереднього набору дисків.
- CMake вмикає Марію з PSP, якщо в розпакованих даних PSP є `maria.bin`.
  Він вмикає Марію з Saturn, якщо в `disks/saturn/` є `MARIA.PRG` і `MARIA.CHR`.
  Щоб вимкнути потрібну версію Марії, задайте `-DUSE_PLAYER_MARIA=OFF` або `-DUSE_SATURN_MARIA=OFF`.
- Необов'язково: `-DSOTN_CHARSEL_ART=<тека>` з вашими портретами для екрана вибору персонажа
  (`alucard.webp`, `richter.webp`, `maria_psp.png`, `maria_psx.png`). Замість відсутнього файлу буде портрет із Saturn.
- Необов'язково: `-DSOTN_TITLEMENU_ART=<тека>` (типово `disks/titlemenu/`) для графіки титульного меню та Музичної зали (див. [docs/MENU_JSON.md](docs/MENU_JSON.md)).
- `make pc` — короткий спосіб зібрати з типовими опціями.

Запуск:

```sh
build/pc/sotn
```

Гра читає файли з `build/pc/data` (копія `disks/us` плюс етапи Saturn).
Вікно 1280x720, вигляд 16:9 з масштабом 3. `--wide N` задає інший масштаб.
Налаштування: `build/pc/sotn --ini sotn.ini` читає і записує файл налаштувань (див. «Налаштування»).

### 5. Збирання для Nintendo Switch

```sh
export DEVKITPRO=/opt/devkitpro
cmake -S . -B build/switch -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_SDL_DIR=$HOME/SDL-switch \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/switch
```

Результат збірки — `build/switch/sotn.nro`. Використовуйте обидва прапорці Saturn, якщо розпакували диск Saturn.
Параметр портретів для ПК діє і тут. Для власної піктограми JPEG 256 × 256 додайте `-DSOTN_NRO_ICON=/path/to/icon.jpg`.
Для Nintendo Switch 2 (`libounce`) конфігуруйте через `cmake --preset switch2` і `cmake --build --preset switch2` (див. `CMakePresets.json`). Щоб локально зібрати всі шість архівів релізу, див. [tools/release/README.md](tools/release/README.md).

### 5a. Збирання для Windows

Збірка для Windows — це крос-збирання з MinGW-w64 (`sudo apt install mingw-w64`) у Linux або WSL:

```sh
cmake -S . -B build/win -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=tools/psyz/psyz/cmake/windows-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_STATIC_MODULES=ON -DSOTN_PC_DATA_DIR=data \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/win
```

Збірка створює `build/win/sotn.exe` і `build/win/data/`. Використовуйте обидва прапорці Saturn, якщо розпакували диск Saturn.
Файл EXE містить пакети HD. Кроки копіювання даних, додавання кімнат Saturn і підготовки назви XA наведені в
розділі [Підготовка папки Windows](README_INSTALL.uk.md#3b-підготовка-папки-windows).

### 6. Встановлення на Switch

Порт має власну теку на SD-картці: `/switch/sotn-native/`.

| Шлях на SD-картці | Що це | Звідки |
|---|---|---|
| `/switch/sotn-native/sotn.nro` (або `sotn-<version>-switch1.nro` / `sotn-<version>-switch2.nro` із релізів) | Програма | `build/switch/sotn.nro` або архів релізу (не змішуйте бінарники Switch 1 і Switch 2) |
| `/switch/sotn-native/data/` | Файли гри | `build/switch/data/` (усе, включно з `SATURN/` за наявності Saturn) |
| `/switch/sotn-native/data/ST/<STAGE>/F_<STAGE>.BIN` | Зшиті кімнати Saturn (лише з етапами Saturn) | `build/switch/saturn_stitches/disks/us/ST/` (скопіюйте поверх `data/ST/`) |
| `/switch/sotn-native/voice/jp/`, `voice/psp/` | Набори голосів (необов'язково) | див. «Набори голосів» |
| `/switch/sotn-native/music/` | Музичні файли (необов'язково) | див. «Музичні файли» |
| `/switch/sotn-native/lang/es/` | Іспанський мовний пакет (необов'язково) | `build/lang/es/` (збирається `build.py` або Data Maker із `ULES-00841`) |
| `/switch/sotn-native/menu.json` | Власний макет меню порту (необов'язково) | див. [docs/MENU_JSON.md](docs/MENU_JSON.md) |
| `/switch/sotn-native/sotn.ini` | Налаштування | гра пише його під час першого запуску |

Гра переписує `sotn-xa.cue` під час запуску, якщо існує одна з назв XA.
Файл cue має бути доступним для запису. Він вказує на `data/SD/XA_STR1` або `data/SD/XA_STR1.`.
Гра також пише туди: `sotn.log`, `sotn.prev.log`, `sotn.out.log`
і картки пам'яті `bu00/` та `bu10/` (до 15 файлів у кожній теці; додаткові копії зберігайте ззовні).
Інших файлів не потрібно. Запускайте порт із меню homebrew.

## Налаштування (`sotn.ini`)

Якщо файлу немає, гра записує його з типовими значеннями.
Більшість значень змінює меню порту в грі. Відсутній ключ має типове значення.
Вбудований `menu_default.json` змінює частину початкових значень, доки їх не перевизначено в `sotn.ini` (`scale = max`, `fullscreen = 1`, `minimap = 1`, `minimap_size = 4x4`, `skip_cd_rooms = 1`, `balance_set = saturn`, `dialogue_skip = 1`).
Повний список усіх ключів і значень див. у [docs/INI.md](docs/INI.md).

| Ключ | Значення | Типово | Дія |
|---|---|---|---|
| `scale` | від 1 до 8, `max` | 5 (`max` у типовому меню) | Цілий масштаб пікселя для широкого вигляду. `max` завжди бере найбільший масштаб, що вміщається на екрані. |
| `aspect` | `auto`, `4:3`, `16:10`, `16:9`, `21:9`, `2.39:1`, `32:9` | `auto` | Форма зображення всередині вікна. `auto` повторює форму вікна чи екрана. |
| `fullscreen` | 0, 1 | 0 (`1` у типовому меню) | ПК: запуск у безрамковому повноекранному режимі. F11 (або F4) перемикає його в грі; Esc виходить із нього, другий Esc закриває гру. |
| `voice` | `ps1`, `jp`, `psp` | `ps1` | Набір голосів. `jp` і `psp` потребують кліпів у `voice/`; замість відсутнього кліпу звучить голос PS1. |
| `sound_mode` | `stereo`, `mono`, `save` | `stereo` | `stereo` вмикає стерео в новій грі та після завантаження. Режим можна змінити в Settings > Sound. `mono` фіксує моно. `save` відновлює режим із запису та початкове правило нової гри. |
| `stereo_pan` | `strong`, `ps1` | `strong` | `strong` панорамує позиційні звуки та звуки об’єктів рівня за шириною кадру. `ps1` повертає початкову панораму, а звичайні звуки відтворює по центру. |
| `rumble` | `off`, `damage`, `sound` | `sound` | Вібрація при втраті HP (`damage`), також від близьких звуків (`sound`) або вимкнена (`off`). |
| `language` | `en`, `uk`, `es` | `en` | Мова. Зміна потребує перезапуску. `es` потребує `lang/es/`; без пакета показує англійську. |
| `buttons` | `auto`, `switch`, `xbox`, `psx` | `auto` | Значки кнопок у меню. `auto` визначається за геймпадом. |
| `menu_confirm` | `auto`, `east`, `south`, `right`, `bottom` | `auto` | Кнопка геймпада для підтвердження в меню (`east` — права, `south` — нижня). |
| `jp_cards` | `extra`, `jp`, `off` | `extra` | Дві японські картки фамільярів: поруч із предметами США, у місцях японської/PlayStation Portable версій або без них. Читається під час запуску. |
| `relic_toggle` | `modern`, `stock` | `modern` | Вигляд перемикача реліквій. |
| `skip_cd_rooms` | 0, 1 | 0 (`1` у типовому меню) | 1: двері в CD-кімнату завантаження (коридор між двома зонами) ведуть одразу в наступну зону. 0: гравець проходить кімнату, як на диску. |
| `quick_item` | 0, 1 | 1 | 1: Кишеня. Їжу, зілля або Квиток читача, вибрані на екрані Спорядити (угорі праворуч біля рук), можна використати клавішею L1 (L на Switch, `Q`). 0: вимкнено. |
| `dialogue_skip` | 0, 1 | 0 (`1` у типовому меню) | 1: Start прискорює діалог, а Cross розкриває або гортає кожне вікно. |
| `title_menu` | 0, 1 | 1 | 1: натискання Start на титульному екрані відкриває меню у стилі Saturn. 0: Start запускає гру одразу, як на PS1. |
| `show_loading_text` | 0, 1 | 0 | 1: під час завантаження етапу видно напис NOW LOADING («Загрузка») і логотип. 0: екран лишається чорним. |
| `room_edge_fade` | 0, 1 | 1 | 1: у кімнаті, вужчій за широкий кадр, за її лівим і правим краєм нічого не видно (чорне), а крайній тайл темніє до чорного на зовнішніх 8 пікселях. У меню немає: лишається ввімкненим, якщо не змінити тут. |
| `balance_set` | `port`, `ps1`, `saturn` | `port` (`saturn` у типовому меню) | Базовий пресет балансу. Окремі перемикачі зберігають цей набір для решти правил. |
| `minimap` | 0, 1 | 0 (`1` у типовому меню) | Показувати відкриті кімнати в кутовій мінікарті під час гри. |
| `hd_textures` | 0, 1 | 1 | Замінювати оригінальні зображення на HD-текстури, коли вони є. |
| `room_stitch` | 0, 1 | 0 | Тест: деякі сусідні кімнати грають як одна широка кімната. |
| `spawn` | назва або порожньо | порожньо | Тестова точка старту (наприклад `np3-stage15-door`, `marble-soul`, `caverns-soul`, `reverse-trapdoor-underground`, `reverse-marble-soul`, `reverse-caverns-soul`; див. `src/pc/spawn_point.c`). |
| `cheat_refill` | 0, 1, 2 | 0 | Режим Бога: HP, MP і серця завжди повні. 2: на цей сеанс. |
| `cheat_invincible` | 0, 1, 2 | 0 | Удари не шкодять. 2: на цей сеанс. |
| `cheat_walls` | 0, 1, 2 | 0 | Туман проходить крізь будь-яку стіну і не закінчується. 2: на цей сеанс. |
| `cheat_items` | 0, 1, 2 | 0 | Уся зброя, предмети і реліквії. 2: на цей сеанс. |
| `cheat_map` | 0, 1, 2 | 0 | Уся мапа обох замків. 2: на цей сеанс. |
| `cheat_max_level` | 0, 1, 2 | 0 | Алукард і всі фамільяри переходять на рівень 99. 2: на цей сеанс. |
| `cheat_skip_prologue` | 0, 1 | 0 | Нова гра починається за Алукарда біля брами замку. |
| `editor` | 0, 1 | 0 | Сторінка редактора тайлів на порту 8080. Без пароля: вмикайте лише в довіреній мережі. |
| `overlay` | 0, 1 | 0 | У куті видно етап, кімнату і чити. |
| `fps` | 0, 1 | 0 | У куті видно кадри за секунду. |
| `music_source` | `original`, `enhanced` | `original` | `enhanced` відтворює відповідні файли з `music/` (див. «Музичні файли»); `original` грає музику з диска та Saturn. |

Ігри, збережені з увімкненими читами (або завантажені з такого збереження), записуються в окремий слот із червоною позначкою `C` і ніколи не перезаписують чисте збереження.
Етапи Saturn і Марія — опції збирання, а не налаштування.

## Набори голосів

`tools/voicepack/extract_voice.py` створює `voice/jp/` і `voice/psp/` з образу PSP.
Йому потрібні два файли-маніфести, що зіставляють кожен звук із кліпом в образі.
Маніфестів поки немає в цьому репозиторії, тож лише з нього набори голосів не зробити.
Без них гра використовує голоси PS1.
План маніфестів у git (без аудіо, без тексту): [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md).

## Українська мова

Текст, шрифти і намальовані написи лежать у `tools/lang/uk/` (див. `tools/lang/FORMAT.md`).
Збирання створює пакет із цих файлів і диска US.
Десять написів містять пікселі оригінальних зображень: п'ять заголовків вибору файлу, табличка імені і таблички HUD.
Цих десяти написів немає в git. Вони беруться з `ps1vram_uk.bin` українського мода для Xbox 360.
Покладіть цей файл у `games/`, і збирання їх додасть. Без нього ці написи лишаються англійською.
Файли мода поки не публічні.

## Іспанська мова

Джерела іспанського пакета лежать у `tools/lang/es/`. Коли в `games/` є європейський образ PlayStation Portable (`ULES-00841`) або його вибрано в Data Maker,
`build.py` і Data Maker збирають `lang/es/` поруч із програмою (без маніфестів озвучення).
Оберіть **Іспанська** у налаштуваннях мови (`language = es` у `sotn.ini`) і перезапустіть гру. Якщо `lang/es/` відсутня або неповна, гра показує англійську.

## Музичні файли

Будь-який трек можна замінити власним аудіофайлом. Аудіо в репозиторії немає.

### 1. Покладіть файли в папку `music`

Створіть папку з назвою `music` тут:

| Система | Папка |
|---|---|
| Windows | `music\` поруч із `sotn.exe` |
| Linux | `music/` поруч із `sotn` (або `out/pc/music/` при збиранні через `build.py`) |
| Switch | `/switch/sotn-native/music/` на SD-карті |

### 2. Назва і формат

Назва файлу — ID треку з таблиць нижче та розширення, наприклад `30F.flac` або `SD25.mp3`.
ID пишіть великими літерами, розширення — малими.

| Формат | Вимоги |
|---|---|
| `.flac` | 44100 Гц, моно або стерео |
| `.mp3` | 44100 Гц, моно або стерео |
| `.ogg` (Vorbis) | 44100 Гц, лише стерео, не довше 10 хвилин |
| `.wav` | PCM, бажано 44100 Гц стерео |

Файл має тривати щонайменше 1 секунду.
Якщо для треку є кілька файлів, гра бере спершу FLAC, потім PCM WAV, потім файл із найвищим бітрейтом.

**Зациклені треки потребують досить довгого файлу.** Гра повторює ту саму частину, що й на PS1.
Без `loops.txt` файл має бути не коротшим, ніж указано в стовпці «Мін. довжина». Коротший файл гра ігнорує.

### 3. Увімкніть

Після копіювання перезапустіть гру. Потім виберіть **Музика** → **Покращена**:

- меню L3+R3 → **Мова і звук** → **Музика**
- або титульний екран → **Налаштування** → **Звук** → **Музика**

(У `sotn.ini`: `music_source = enhanced`.)

Трек без файлу грає оригінальну музику: з диска PS1, а треки Saturn — із файлів Saturn у `data/SATURN/music/`.
Тому можна замінити хоч один трек.
Якщо меню показує **Оригінал немає файлів**, гра не знайшла в `music` жодного файлу з потрібною назвою.
Самі лише `SD23`, `SD28` і `SD2D` перемикач не відкривають. Замінені файли грають і в Музичній залі.

### Треки PS1

Назви — як у Музичній залі. «—» означає, що місце тут не вказане: послухайте трек у Музичній залі.

| Файл | Трек | Де грає | Мін. довжина |
|---|---|---|---|
| `301` | Lost Painting | Forbidden Library, Anti-Chapel, Reverse Caverns | 2:21 |
| `303` | Curse Zone | Floating Catacombs | 3:21 |
| `305` | Requiem for the Gods | Royal Chapel | 3:58 |
| `307` | Rainbow Cemetery | Catacombs | 4:57 |
| `309` | Wood Carving Partita | Long Library | 5:01 |
| `30B` | Crystal Teardrops | Underground Caverns | 5:21 |
| `30D` | Marble Gallery | Marble Gallery | 2:29 |
| `30F` | Dracula's Castle | Castle Entrance | 3:08 |
| `311` | The Tragic Prince | Clock Tower | 7:19 |
| `313` | Tower of Mist | Outer Wall | 5:06 |
| `315` | Door of Holy Spirits | Reverse Colosseum | 1:43 |
| `317` | Dance of Pales | Olrox's Quarters | 4:36 |
| `319` | Abandoned Pit | Abandoned Mine, Cave | 4:26 |
| `31B` | Heavenly Doorway | Castle Keep, Reverse Castle Keep | 4:20 |
| `31D` | Festival of Servants | Битви з босами | 2:26 |
| `31F` | Dance of Illusions | — | 3:10 |
| `321` | Prologue | Пролог | 1:46 |
| `323` | Wandering Ghosts | Colosseum | 4:15 |
| `325` | The Door to the Abyss | Center Cube, Reverse Center Cube | 3:31 |
| `327` | Metamorphosis | — | грає раз |
| `328` | Metamorphosis II | — | грає раз |
| `329` | Metamorphosis III | — | грає раз |
| `32A` | Звук вітру (немає в Музичній залі) | Castle Entrance, початок гри | 2:01 |
| `32C` | Тихий вітер (немає в Музичній залі) | Castle Entrance, початок гри | 2:01 |
| `32E` | Dance of Gold | Alchemy Laboratory | 3:25 |
| `330` | Enchanted Banquet | Кошмар із сукубом | 3:52 |
| `332` | Prayer | Екран вибору збереження | 1:56 |
| `334` | Death Ballad | Битви з босами | 4:25 |
| `336` | Blood Relations | — | 2:53 |
| `338` | Final Toccata | Зони оберненого замку та боси | 8:30 |
| `33A` | Black Banquet | — | 4:04 |
| `33C` | I Am the Wind | Фінальні титри | грає раз |
| `33D` | Silence | — | грає раз |
| `33E` | Land of Benediction | Кінець гри (загибель) | грає раз |
| `33F` | Nocturne | Пісня фамільяра-феї | грає раз |
| `340` | Moonlight Nocturne | Текст прологу | грає раз |

### Треки Saturn

Для цих треків мінімальної довжини немає. Останній стовпець — ID для `loops.txt`.

| Файл | Трек | Де грає | ID у `loops.txt` |
|---|---|---|---|
| `SD23` | Guardian | Лише Музична зала | — |
| `SD24` | Master Librarian | Long Library, коли Алукард прибуває за Квитком читача | `545` |
| `SD25` | Vampire Killer remix 1 | Underground Garden | `539` |
| `SD26` | Chaconne c-moll A | Cursed Prison (по черзі з `SD27`) | `53D` |
| `SD27` | Chaconne c-moll B | Cursed Prison (по черзі з `SD26`) | `541` |
| `SD28` | Beginning remix 2 | Лише Музична зала | — |
| `SD29` | Beginning remix 1 | Hell Garden | `53B` |
| `SD2A` | Bloody Tears remix 1 | Тема Ріхтера біля входу до замку | `543` |
| `SD2B` | Bloody Tears remix 2 | Бій із Ватажком скелетів | `535` |
| `SD2C` | Vampire Killer remix 2 | Soul Prison; тема Марії зі Saturn біля входу до замку | `53F` (в'язниця), `537` (Марія) |
| `SD2D` | Chaconne c-moll | Лише Музична зала | — |

### Точки повтору: `loops.txt` (необов'язково)

Текстовий файл `music/loops.txt`, по рядку на трек:

```
ID start loop_start loop_end level
```

`start`, `loop_start` і `loop_end` — номери семплів при 44100 Гц.
`level` — гучність у 1/256 (256 = без змін, лише для FLAC і MP3); його можна не писати.

- Треки PS1: повтор має бути такий самий завдовжки, як на PS1 (у межах 1 секунди). Інакше гра бере часи PS1.
- Треки Saturn: без рядка повторюється весь файл. Файл `.ogg` може також мати тег `LOOPSTART`.

### Допоміжний скрипт

`tools/music/ost_map.py` потребує Python:

```sh
# називає файли офіційного саундтреку (KICA-7760) і пише loops.txt
python3 -I tools/music/ost_map.py copy "/шлях/до/саундтреку" "out/music"
# конвертує файли з назвами за ID (30F, SD2C, ...) у стерео FLAC 44100 Гц; потрібен FFmpeg
python3 -I tools/music/ost_map.py import "/шлях/до/аудіо" "out/music"
```

В альбомі деякі треки коротші за повтор PS1. Для них лишається музика з диска.

## Звуки й музика етапів Saturn

Етапи Saturn, Марія зі Saturn і Музична зала використовують звуки та музику з диска Saturn (`T-9527G`).
Без них гра відтворює звуки-замінники PS1, музику PS1 під час гри і треки PS1 у Музичній залі.

1. Отримайте код програвача звуків (один раз) для секвенсованих ефектів: `git submodule update --init --recursive tools/saturn/sound-player`.
2. Додайте `-DENABLE_SATURN_STAGES=ON` для музики Saturn (`SD*.ogg`) і кліпів коня, та `-DSATURN_STAGE_AUDIO=ON` для секвенсованих звукових ефектів.
   `build.py` вмикає обидва прапорці, коли є файли Saturn.
3. Зберіть. Крок `saturn_stage_audio` запускає `tools/saturn/saturn_audio.py` і створює:

| Файл | Призначення |
|---|---|
| `data/SATURN/music/SD23.ogg` – `SD2D.ogg` | 11 треків Ogg Vorbis (`vorbis_rs` / aoTuV) для Музичної зали й гри: Підземний сад (`SD25`), Пекельний сад (`SD29`), Проклята в'язниця A і B (`SD26`, `SD27`), В'язниця душ і вхід Марії Saturn (`SD2C`), Ватажок скелетів (`SD2B`), вхід Ріхтера (`SD2A`), Майстер-бібліотекар при телепорті квитком читача (`SD24`), а також треки Музичної зали (`SD23`, `SD28`, `SD2D`) |
| `data/ST/STAGE15/sfx/<id>.wav` | 16 звуків Саду (`8F7.wav` ... `913.wav`) |
| `data/ST/STAGE16/sfx/<id>.wav` | 5 звуків В'язниці (`8FE.wav` ... `903.wav`) |
| `data/SATURN/sfx/<id>.wav` | Звуки Марії зі Saturn (`SD_MARI.CRT`) і кліпи поїздки верхи (`5DB.wav`, `5DC.wav`) |

Крок читає `0.BIN`, `STAGE_15.PRG`, `STAGE_16.PRG`, звукові пакунки `SD_*.CRT`, `SD/SDD2.PCM` і `SD/SD23.PCM`–`SD2D.PCM` із `disks/saturn/`. Якщо файлу або програвача звуків немає, у журналі збирання з'являється рядок `[saturn-audio]`, і збирання триває далі. Уже наявні файли повторно не генеруються. Скрипт можна також запустити вручну: `tools/saturn/saturn_audio.py --help`.

У журналі гри видно, який саме файл програвся:
`[satsfx] STAGE16 901: file ST/STAGE16/sfx/901.wav ...` або `... no file ..., PS1 stand-in ...`,
та `[music] ...: file data/SATURN/music/SD2B.ogg ...` у бою з босом.

## Подяки

- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp): Luciano Ciccariello (Xeeynamo) і всі учасники. Інструменти, яким вони дякують, — у [README.upstream.md](README.upstream.md).
- [psyz](https://github.com/Xeeynamo/psyz) від Xeeynamo (MIT), з SDL (libsdl.org) і cimgui.
- sotn-vita від artesanalintelligence: шаблони даних для ПК (`tools/pcdata`), підключення босів і схема статичних модулів psyz.
- [sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) (AGPL-3.0): етапи Saturn, екран вибору персонажа, правила балансу Saturn (`src/pc/saturn_balance.c`), завантажувач зброї (`src/saturn_assets/`) і виправлення роздрібних помилок C182 перенесено з його перекладу коду Saturn.
- devkitPro і його форк SDL для Switch.
- [saturn-sound-player](https://github.com/sozud/saturn-sound-player) (MIT) з [Ymir](https://github.com/StrikerX3/Ymir) (GPL-3.0, `tools/saturn/sound-player`): офлайн-рендерер секвенсованих звукових ефектів Saturn (`saturn-sfx`).
- [jsmn](https://github.com/zserge/jsmn) від Serge Zaitsev (MIT, `src/pc/jsmn.h`): JSON-парсер для `menu.json`.
- [dr_mp3](https://github.com/mackron/dr_libs) v0.7.5 і dr_flac v0.13.5 від David Reid (public domain або MIT-0, `src/pc/dr_mp3.h`, `src/pc/dr_flac.h`, коміт dr_libs 7f032b9): декодери музичних файлів.
- [stb_vorbis](https://github.com/nothings/stb) v1.25 від Sean Barrett (public domain або MIT, `src/pc/stb_vorbis.c`): декодер музики Ogg Vorbis.
- [vorbis_rs](https://github.com/ComunidadAylas/vorbis-rs) від Alejandro González з aoTuV libvorbis і libogg (BSD-3-Clause, у `tools/saturn/assets`): кодувальник музики Saturn.
- [Alegreya Sans](https://github.com/huertatipografica/Alegreya-Sans) від The Alegreya Sans Project Authors (SIL Open Font License 1.1, `tools/lang/fonts/OFL-AlegreyaSans.txt`).
- Picoripi: інструмент українського перекладу.

Castlevania і Symphony of the Night — торгові марки Konami. Проєкт не пов'язаний із Konami.

## Ліцензія

GNU Affero General Public License v3 (див. [LICENSE](LICENSE)), як і sotn-decomp.
Підмодулі та шрифти мають власні ліцензії.
