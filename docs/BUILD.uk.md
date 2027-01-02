# Збирання з коду

Ця сторінка для розробників і для гравців, які хочуть зібрати гру самі.
Гравцям, які хочуть готовий реліз, потрібні [посібник гравця](https://customfw.xyz/sotn-decomp/), [README_INSTALL.uk.md](../README_INSTALL.uk.md) і [DATAMAKER.uk.md](DATAMAKER.uk.md).

У цьому репозиторії немає даних гри. Покладіть власні диски в `games/` (для `build.py`) або в `disks/` (ручна збірка).

## Збирання через `build.py`

1. Отримайте код. Клонуйте його в Linux або у WSL 2 (див. «Windows» нижче):

   ```sh
   git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-reborn.git sotn-native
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
  Десяти написам ще потрібен `ps1vram_uk.bin` (див. [LANGUAGES.uk.md](LANGUAGES.uk.md)). Без нього вони лишаються англійською. Релізні програми вже містять ці написи, тож гравцям цей файл не потрібен.
- В `out/sd/` немає `sotn.ini`. Гра записує його під час першого запуску. Скопійований файл замінив би ваші налаштування.
- Файли гри в `out/` — жорсткі посилання на файли в `build/auto/`. Вони займають місце на диску лише один раз.
- Якщо в `games/` є `ULES-00841`, `build.py` також збирає `lang/es/` для іспанської мови. Якщо є образ PSP та обидва маніфести озвучення (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) у `games/`, збирання видобуває `voice/jp/` і `voice/psp/`.
- Для меню титульного екрана у стилі Saturn і необов'язкової HD-графіки Музичної зали покладіть локальні файли графіки в `disks/titlemenu/` перед збиранням (див. [MENU_JSON.md](MENU_JSON.md)). Без п'яти файлів титульного меню START відкриває вибір файлу.

### Windows

`build.py` і `build.bat` створюють збірку для Linux. Вона працює у WSL 2, а WSLg показує її вікно.
Є й нативна збірка для Windows (`sotn.exe`). Це ручна збірка MinGW, див. «Збирання для Windows» нижче.
`build.bat` потребує WSL 2 з Ubuntu. Якщо його немає, `build.bat` виводить команду встановлення (`wsl --install -d Ubuntu-24.04`).

Клонуйте репозиторій усередині WSL, наприклад у `\\wsl.localhost\Ubuntu-24.04\home\<користувач>\`.
Клон на диску Windows (`C:\`, `D:\`) теж працює, але збирання там значно повільніше.
Якщо клонуєте через Git for Windows, вимкніть заміну кінців рядків: `git clone -c core.autocrlf=false ...`.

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
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-reborn.git sotn-native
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
  `MARIA.*`, `MAR_W.CHR`, `WEAPON0.*`, `ALUCARD.PRG`, `ALC_W.CHR`, `RICHTER2.*`, `RIC_W2.CHR`,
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
- Необов'язково: `-DSOTN_TITLEMENU_ART=<тека>` (типово `disks/titlemenu/`) для графіки титульного меню та Музичної зали (див. [MENU_JSON.md](MENU_JSON.md)).
- `make pc` — короткий спосіб зібрати з типовими опціями.

Запуск:

```sh
build/pc/sotn
```

Гра читає файли з `build/pc/data` (копія `disks/us` плюс етапи Saturn).
Вікно 1280x720, вигляд 16:9 з масштабом 3. `--wide N` задає інший масштаб.
Налаштування: `build/pc/sotn --ini sotn.ini` читає і записує файл налаштувань (див. [SETTINGS.uk.md](SETTINGS.uk.md) і [INI.md](INI.md)).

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
Для Nintendo Switch 2 (`libounce`) конфігуруйте через `cmake --preset switch2` і `cmake --build --preset switch2` (див. `CMakePresets.json`). Щоб локально зібрати всі шість архівів релізу, див. [tools/release/README.md](../tools/release/README.md).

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
Файл EXE містить усі пакети HD (це збірка з вихідного коду; див. «Релізна збірка» нижче). Кроки копіювання даних, додавання кімнат Saturn і підготовки назви XA наведені в
розділі [Підготовка папки Windows](../README_INSTALL.uk.md#3b-підготовка-папки-windows).

### Картинки намальованої карти замку

Наша власна графіка карти лежить у `tools/castlemap/art/` і потрапляє в програму.
Картинки кімнат (`tiles_*`, `fog_*`) беруться з ваших дисків. `build.py` їх не створює. Зробіть їх після першого збирання, а потім зберіть ще раз:

```sh
python3 tools/castlemap/make.py --repo . --out disks/castlemap --saturn build/auto/pc
```

`--saturn` вказує на папку збирання CMake з етапами Saturn (наприклад, `build/auto/pc` або `build/win`). Без диска Saturn не додавайте цей параметр.
Скрипту потрібні Python з NumPy і Pillow.

### Релізна збірка

`-DSOTN_PUBLIC_BUILD=ON` (типово `OFF`) не вкладає в програму HD-пакети `en`, `uk`, `es`, картинки кімнат і англійські субтитри PSP.
Тоді Data Maker записує їх у `data/HD/` і `data/CASTLEMAP/` поруч із грою. `tools/release/make_release.sh` використовує цей параметр.

### 6. Встановлення на Switch

Порт має власну теку на SD-картці: `/switch/sotn-native/`.

| Шлях на SD-картці | Що це | Звідки |
|---|---|---|
| `/switch/sotn-native/sotn.nro` (або `sotn-reborn-<version>-switch1.nro` / `sotn-reborn-<version>-switch2.nro` із релізів) | Програма | `build/switch/sotn.nro` або архів релізу (не змішуйте бінарники Switch 1 і Switch 2) |
| `/switch/sotn-native/data/` | Файли гри | `build/switch/data/` (усе, включно з `SATURN/` за наявності Saturn) |
| `/switch/sotn-native/data/ST/<STAGE>/F_<STAGE>.BIN` | Зшиті кімнати Saturn (лише з етапами Saturn) | `build/switch/saturn_stitches/disks/us/ST/` (скопіюйте поверх `data/ST/`) |
| `/switch/sotn-native/voice/jp/`, `voice/psp/` | Набори голосів (необов'язково) | див. [AUDIO_VOICES.uk.md](AUDIO_VOICES.uk.md) |
| `/switch/sotn-native/music/` | Музичні файли (необов'язково) | див. [MUSIC.uk.md](MUSIC.uk.md) |
| `/switch/sotn-native/lang/es/` | Іспанський мовний пакет (необов'язково) | `build/lang/es/` (збирається `build.py` або Data Maker із `ULES-00841`) |
| `/switch/sotn-native/menu.json` | Власний макет меню порту (необов'язково) | див. [MENU_JSON.md](MENU_JSON.md) |
| `/switch/sotn-native/sotn.ini` | Налаштування | гра пише його під час першого запуску |

Гра переписує `sotn-xa.cue` під час запуску, якщо існує одна з назв XA.
Файл cue має бути доступним для запису. Він вказує на `data/SD/XA_STR1` або `data/SD/XA_STR1.`.
Гра також пише туди: `sotn.log`, `sotn.prev.log`, `sotn.out.log`
і картки пам'яті `bu00/` та `bu10/` (до 15 файлів у кожній теці; додаткові копії зберігайте ззовні).
Інших файлів не потрібно. Запускайте порт із меню homebrew.
