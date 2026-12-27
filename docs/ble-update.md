# Keypad 1.18.0: aktualizacje po BLE, lampki i reset telefonów

## Aktualizacja z komputera

1. Przytrzymaj pauzę (SW2) przez 5 s. Lampki 1 i 3 migają na przemian z 2. Bez modułu radia przytrzymanie działa też jak zwykła pauza; z modułem do czasu wejścia w ten tryb wysyła opór klawisza 2.
2. Zbuduj i wyślij:

```sh
.venv/bin/python build.py
.venv/bin/python update_ble.py send
```

`update_ble.py info` pokazuje wersję na keypadzie. Tryb kończy się po aktualizacji, po krótkim wciśnięciu pauzy albo po 5 minutach bezczynności. iPhone jest w tym czasie rozłączony, a komputer nie paruje się z keypadem.

Firmware jest podpisany (ECDSA P-256). Keypad sprawdza podpis, typ płytki i rozmiar przed zapisem, a SHA-256 po zapisie. Nowa wersja zostaje potwierdzona po 10 s działania; wcześniejszy reset przywraca poprzednią.

**`keys/update-signing-key.pem` trzeba mieć w kopii zapasowej i trzymać w tajemnicy.** Bez niego pozostaje tylko USB.

## Awaryjnie przez USB (Linux)

```sh
toolchain/esptool_py/esptool --chip esp32c6 --port /dev/ttyACM0 write-flash 0xe000 build/keypad/boot_app0.bin 0x10000 build/keypad/IPhoneRemote.ino.bin
```

`boot_app0.bin` jest potrzebny: po aktualizacji BLE aktywne może być drugie miejsce w pamięci. NVS (parowanie) leży pod `0x9000` i nie jest ruszane. Układ pamięci: `min_spiffs`, dwa miejsca po 1,9 MB.
Pełna kopia płytki sprzed zmiany: `backups/keypad-1.7.0-full/flash-full.bin` (zawiera klucze parowania; nie udostępniać).

## Lampki

- Brak połączenia: światło płynnie przechodzi 1 → 2 → 3 → 1, po 0,6 s na lampkę.
- Połączenie: wszystkie migają 3 razy, potem stałe światło.
- Kręcenie gałką przy połączonym telefonie: lampki 1-2-3 są paskiem głośności, każda to 1/3 ze 100% (2/3 = dwie pełne, pomiędzy ostatnia świeci częściowo, 0% = wszystkie zgaszone). Pokazują poziom gałki. 1,5 s po ostatnim ruchu wraca zwykłe światło, a wciśnięcie klawisza przywraca je od razu.
- Wciśnięcie przy połączonym telefonie: lampka klawisza łagodnie przygasa i rozjaśnia się (0,7 s). Bez połączenia działa tylko animacja. Nie jest to potwierdzenie, że telefon wykonał polecenie.

Klawisze od lewej: 1 cofanie (SW3), 2 pauza (SW2), 3 następny (SW1). Gałka: głośność radia, gdy moduł radia odpowiada, inaczej głośność iPhone'a. Bez modułu telefon jest ustawiany na poziom gałki po połączeniu i po utracie modułu. Moduł: `docs/radio-module.md`.

## Reset telefonów

W ciągu 10 s od włączenia wciśnij klawisz 1 („cofanie”, SW3) i trzymaj bez przerwy 5 s. Dziesięć szybkich mignięć potwierdza usunięcie parowań i przypisań. Na iPhonie wybierz „Zapomnij to urządzenie” i sparuj `C6-iPhone-Pilot` ponownie. Gdy zapisanego telefonu nie ma przez 5 s, sterowanie przejmuje jedyny inny połączony i sparowany telefon.

## Powrót do ostatniego telefonu

Keypad rozgłasza się bez przerwy co 20–40 ms, a zapisany telefon łączy się sam. Połączenie, które nie nadaje się do użycia, jest zrywane, żeby telefon połączył się od nowa. W BLE połączenie nawiązuje telefon: po „Rozłącz” lub „Zapomnij” w iPhonie trzeba stuknąć keypad ręcznie.

## Ulubione: pominięte

Polecenie „Lubię to” (`remote.py like`) iPhone przyjmuje, ale Apple Music je ignoruje (test 2026-12-22). Wariant ze skrótem przez AssistiveTouch wycofano na życzenie użytkownika. Klawisz 3 od razu włącza następny utwór.

## Testy

`tests/run_unit_tests.py` (bez sprzętu) i `tests/ble_update_hardware.py` (keypad w trybie aktualizacji; same błędne pliki, które muszą zostać odrzucone).
