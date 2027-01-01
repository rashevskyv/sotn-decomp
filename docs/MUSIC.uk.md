# Замінна музика

Будь-який трек можна замінити власним аудіофайлом. Аудіо в репозиторії немає.
Сторінка налаштувань: [SETTINGS.uk.md](SETTINGS.uk.md). Музика Saturn, яку гра створює з вашого диска Saturn: [AUDIO_VOICES.uk.md](AUDIO_VOICES.uk.md).

Відоме обмеження (реліз 0.8.342): замінна музика ще не підтверджена на консолях. Switch може й далі грати оригінальний трек.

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

**Альтернативна** (`music_source = alternative`) грає аранжування *Harmony of Despair* з `music/hd/` ([їх створює Data Maker](DATAMAKER.uk.md)): `301`, `30F`, `311`, `31D`, `31F`, `334` і `SD25`. Інші треки грають як **Покращена**.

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
| `SD24` | Master Librarian | Long Library, Алукард у бібліотекаря (пішки або за Квитком читача). Без файлу: мелодія PS1 | `545` |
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
