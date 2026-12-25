# Набори голосів і звуки Saturn

## Набори голосів

`tools/voicepack/extract_voice.py` створює `voice/jp/` і `voice/psp/` з образу PSP.
Йому потрібні два файли-маніфести, що зіставляють кожен звук із кліпом в образі.
Data Maker має ці списки вбудованими (`tools/datamaker/voice_jp.json`, `voice_psp.json`). Виберіть диск PSP, і він зробить кліпи ([DATAMAKER.uk.md](DATAMAKER.uk.md)).
`extract_voice.py` і `build.py` потребують файлів маніфестів (`manifest_voice_jp.json`, `manifest_voice_pspen.json`).
Без кліпів гра використовує голоси PS1. У релізних архівах кліпів немає.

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
