# Посібник зі встановлення

English: [README_INSTALL.md](README_INSTALL.md). Огляд проєкту: [README.uk.md](README.uk.md).

**У цьому репозиторії немає ігрових даних.** Потрібен ваш власний диск Castlevania: Symphony of the Night
(PlayStation, США, SLUS-00067). Збірка читає образ вашого диска і створює ігрові файли на вашому комп'ютері.
Не просіть образи дисків чи ігрові дані. Не поширюйте їх.

## 1. Що потрібно

| Що | Деталі |
|---|---|
| Обов'язковий диск | PlayStation, США, SLUS-00067. Зберігайте `.cue` та всі треки `.bin` з копії свого диска разом. |
| Додатковий диск PSP | The Dracula X Chronicles, Європа, ULES-00841 (`.iso` або `.cso`). Додає Марію як ігрового персонажа й назви фамільярів із PSP. |
| Додатковий диск Saturn | Akumajou Dracula X, Японія, T-9527G (`.bin` і `.cue`). Додає етапи Saturn, звуки й зображення для вибору персонажа. |
| Система для збірки | Ubuntu 24.04, зокрема у WSL 2 на Windows. Перша збірка завантажує інструменти й залежності. |
| Вимоги для Windows | 64-бітна Windows 10 або 11 і відеодрайвер з OpenGL 3.3. |
| Вимоги для Switch | Консоль з Atmosphère та hbmenu, а також SD-карта. |

Якщо маєте CHD зі свого диска, спочатку розпакуйте його. Установіть `mame-tools` і виконайте
`chdman extractcd -i game.chd -o game.cue`. Використайте отримані файли CUE і BIN.
Розпакуйте архіви ZIP, 7z і RAR перед копіюванням файлів.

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
git clone -c core.autocrlf=false --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git ~/sotn-native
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

- Якщо всі потрібні файли PSP видобуто, конфігурація вмикає Марію.
- Щоб використати власну піктограму Windows, додайте `-DSOTN_ICON=/path/to/icon.ico` до команди CMake.
- Щоб використати власні портрети, перегляньте `SOTN_CHARSEL_ART` у розділі [Збірка для ПК](README.uk.md#4-збирання-для-пк-linux).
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
|-- music\           додатково (крок 5)
|-- voice\           додатково (крок 5)
|-- bu00\  bu10\      збереження, які створює гра
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Скопіюйте всю папку `data/`. Під час запуску гра перевіряє наявність `data/BIN/F_TITLE0.BIN`.
Для музики з диска збережіть `data/SD/XA_STR1`. Пакети HD вбудовані в програму.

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
Збережіть назву `sotn.nro`.

```text
/switch/sotn-native/
|-- sotn.nro
|-- data/            повна папка з даними ваших дисків
|-- sotn-xa.cue      гра перезаписує його за наявності файлу XA
|-- sotn.ini         створює гра
|-- music/           додатково (крок 5)
|-- voice/           додатково (крок 5)
|-- bu00/  bu10/     збереження, які створює гра
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Залиште папку встановлення доступною для запису. Гра може використати `data/SD/XA_STR1` або `data/SD/XA_STR1.`.
Пакети HD вбудовані в NRO. Копіюйте результат своєї збірки, щоб зберегти файли кімнат Saturn, якщо ви їх увімкнули.
Папка для SD-карти займає близько 684 МБ із файлами PSP і Saturn, без додаткової музики й голосів.

1. Вставте SD-карту в консоль і запустіть Atmosphère.
2. Відкрийте hbmenu через гру для доступу до повної пам'яті. Потім запустіть **Castlevania: SOTN**.
3. У меню порту виберіть **EXIT GAME** і підтвердьте вихід, щоб повернутися до hbmenu.

Використовуйте файл налаштувань цього встановлення. Якщо гра одразу повертається до hbmenu,
відкрийте `/switch/sotn-native/sotn.log` і знайдіть рядок `[boot] data dir`.

## 5. Необов'язково: музика і голос

**Музика (`music/`).** Покращена музика використовує ваші файли. Для відсутніх треків гра відтворює музику XA з диска.
У папці лежать `<id треку>.mp3` або `.flac` (44100 Гц) і необов'язковий `loops.txt`.
Використайте пронумеровані файли зі своєї копії офіційного саундтреку (KICA-7760). Інструмент створить `out/music/`.

```sh
python3 -I tools/music/ost_map.py copy "/path/to/your/soundtrack" "out/music"
```

Скопіюйте `out/music/` поруч із `sotn.exe` (або в `/switch/sotn-native/`), потім у меню порту оберіть MUSIC = ENHANCED.
Аудіо в репозиторії немає.

**Голос (`voice/jp/`, `voice/psp/`).** Це кліпи `<ID>.pcm` (сирі знакові 16 біт, моно, 37800 Гц) для наборів голосів
японського і PSP англійського. `build.py` робить їх з вашого образу PSP через `tools/voicepack/extract_voice.py`, але потрібні
файли `manifest_voice_jp.json` і `manifest_voice_pspen.json` у `games/`. У репозиторії їх немає.
Щоб видобути голоси, використайте нестиснений образ ISO для PSP й установіть `ffmpeg`. За відсутності кліпу гра відтворює англійський голос PS1.
Для Windows скопіюйте створену папку `voice/` поруч із `sotn.exe`. Шукайте її в `out/pc/` або `out/sd/switch/sotn-native/`.
Збірка Switch додає цю папку, якщо кліпи доступні.

## 6. HD-пакети текстур і мова

HD-картинки є частиною цього репозиторію: `tools/lang/textures/{uk,en,common}` (PNG і пакований `.hdt`).
Збірка вбудовує їх у програму для ПК та в NRO для Switch.

- Картинки з `uk/` показуються з українською мовою, з `en/` — з англійською. Картинки з `common/` — з обома.
- Щоб повернути оригінальні зображення, установіть `hd_textures = 0` у `sotn.ini` або виберіть **DISPLAY → HD TEXTURES** у меню порту. Перезапустіть гру.
- Джерела пакетів описано в [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md).

Мова: меню порту (L3 + R3) > LANGUAGE, або `language = uk` (чи `en`) у `sotn.ini`. Зміна потребує перезапуску.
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

- **L3 + R3 (клавіатура `1` + `2`) відкриває меню порту**: мова, екран, призначення клавіш, зручності, чити, карта телепорту.
- L1 (L, `Q`) використовує предмет Кишені. Лівий стик працює як хрестовина. Правий стик рухає огляд.
- `F11` або `F4`: вікно чи повний екран. `Esc` виходить із повного екрана. У вікні `Esc` закриває гру.
- Клавіші й кнопки змінюються в меню порту: CONTROLS > KEY BINDINGS.

## 9. Вирішення проблем

Спершу відкрийте `sotn.log` поруч із `sotn.exe` (на Switch: `/switch/sotn-native/sotn.log`). `sotn.prev.log` — попередній запуск.
Перший рядок показує версію. До звіту про помилку додайте обидва файли. Не надсилайте ігрові дані.

| Проблема | Що робити |
|---|---|
| Повідомлення «Game data not found: data/BIN/F_TITLE0.BIN» | Папки `data` немає або вона не там. Вона має бути поруч із програмою, з `BIN\F_TITLE0.BIN` всередині. Повторіть крок 3b або знову скопіюйте файли для Switch (крок 4). |
| `build.py` пише «no PlayStation disc» | Покладіть `.bin` і `.cue` диска SLUS-00067 у `games/`. Прочитайте рядки, які скрипт друкує про кожен файл. |
| `build.py` пише «Missing tools» | Додайте `--install-deps` до команди збірки або виконайте команди, які вивів скрипт. |
| `build.py` пише про «Windows line ends» | Склонуйте знову з `-c core.autocrlf=false`. |
| Збірка дуже повільна | Клон лежить на диску Windows. Клонуйте всередині WSL (`~/`). |
| Немає музики з диска на Windows | Немає `data\SD\XA_STR1`. Повторіть підготовку папки у WSL. Якщо старий `sotn-xa.cue` вказує на ім’я з крапкою, видаліть цей CUE. Гра створить новий. |
| Вікно не відкривається | Оновіть драйвер відео (OpenGL 3.3). Прочитайте `sotn.log`. |
| Немає HD-картинок | Установіть `hd_textures = 1` і перезапустіть гру. Знайдіть рядки `[hd]` у `sotn.log`. |
| Гра закривається на `Esc` | У вікні `Esc` закриває гру. Для повного екрана використовуйте `F11`. |
| Мова не змінилась | Потрібен перезапуск. |
| Switch: одразу назад у hbmenu | Немає даних у `/switch/sotn-native/data/`. Див. `sotn.log`, рядок `[boot] data dir`. |

Стан: етапи Saturn і Марія як гравець — експериментальні.
