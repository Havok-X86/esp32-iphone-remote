# Moduł radia

Stan 2026-12-26: XIAO nRF52840 ma program 1.1.0 i łączy się z keypadem przez Bluetooth. Elektroniki przy KEY2 jeszcze nie ma: moduł wysyła polecenia do potencjometru, a wciśnięcia pokazuje diodami (zielona = głośniej, czerwona = ciszej, niebieska = keypad połączony).

## Program i Bluetooth

- Keypad (1.14.0 lub nowszy) sam szuka zapisanego modułu i łączy się z nim. iPhone tego nie widzi, więc nie trzeba go parować od nowa.
- Gdy moduł odpowiada, gałka steruje radiem. Po utracie łączności (2–3 s) gałka steruje iPhone'em. Keypad wyrównuje wtedy głośność iPhone'a do poziomu gałki. Po połączeniu z modułem keypad wyrównuje głośność radia do gałki (niżej). Kliknięcia klawiszy 1, 2, 3 zawsze sterują iPhone'em.
- Po włączeniu keypad czeka do 8 s na moduł, zanim ustawi głośność iPhone'a na poziom gałki.
- Polecenia są podpisane wspólnym kluczem i nie da się ich powtórzyć. Obcy telefon jest rozłączany.
- **Zasada: o oporze decyduje keypad, moduł tylko wykonuje.** Polecenie brzmi „podaj N omów”. Nowe funkcje i ustawienia dodawać w keypadzie (`RadioDrive.h`, `PressQueue.h`), żeby nie wyjmować modułu zza radia. W module zostają tylko zabezpieczenia: zakres 4,9–100 kΩ i puszczenie KEY2, gdy keypad milczy przez 1 s (`OutputHold.h`).
- **Gdy ktoś dzwoni** na iPhone'a, KEY2 ma stały opór 33 kΩ aż do odebrania, odrzucenia (keypad odrzuca po 5 s) lub końca dzwonienia, najwyżej 60 s. Kręcenie gałką w tym czasie jest wykonywane potem. Co zrobi radio, zależy od funkcji, której się je nauczy. iPhone musi zezwalać keypadowi na powiadomienia systemowe.
- **Przytrzymanie klawisza 1, 2 lub 3** (od 0,6 s) daje na KEY2 osobny stały opór aż do puszczenia, co najmniej przez 0,5 s. Kliknięcie steruje iPhone'em i działa po puszczeniu klawisza. Bez modułu przytrzymanie liczy się jak kliknięcie. Pauza trzymana 5 s nadal włącza tryb aktualizacji, więc funkcję klawisza 2 trzymać krócej. Klawisz 1 wciśnięty w pierwszych 10 s po starcie nadal służy do resetu telefonów, nie do radia. Pierwszeństwo: dzwonienie, klawisz, głośność.
- **Wyrównanie głośności radia:** radio nie podaje swojej głośności, więc po starcie keypada albo modułu keypad czeka 3 s, ścisza radio do zera i podgłaśnia do poziomu gałki. Przy skali 0–30 trwa to do ok. 14 s. Po samej utracie zasięgu wysyła tylko różnicę, bez ściszania do zera. Dokładność zależy od tempa radia przy przytrzymaniu: jeśli radio zmienia głośność szybciej niż co `STEP` ms, skończy głośniej niż wskazuje gałka. Pierwszą próbę robić z gałką nisko.
- Zawieszony program modułu restartuje się po 8 s, więc przycisk nie zostanie wciśnięty na stałe.

Parowanie (oba urządzenia na USB; tworzy nowy klucz): `.venv/bin/python pair_module.py`

Polecenia keypada przez `remote.py`: `module` (stan), `module_steps 30` (liczba stopni głośności radia, 10–63), `module_hold volup`, `module_hold voldown` , `module_hold call`, `module_hold key1`, `key2`, `key3` (trzyma opór 5 s, do nauki radia), `module_sync` (wyrównaj głośność radia teraz), `module_stop`, `module_forget`.

Ustawienia oporu i czasu, zapisywane w keypadzie (moduł może zostać za radiem):

| Polecenie | Znaczenie |
|---|---|
| `module_ohms 4870 15000` | opór w omach: głośniej, ciszej (4870–100000) |
| `module_times 200 300 100` | ms: trzymanie na krok, trzymanie po ostatnim ruchu, przerwa przy zmianie kierunku |
| `module_keys 7200 10300 21500` | opór w omach przy przytrzymaniu klawisza 1, 2, 3; `0` wyłącza dany klawisz |
| `module_call 33000` | opór w omach, gdy ktoś dzwoni; `0` wyłącza |
| `module_wait 3000` | ms od połączenia do wyrównania głośności radia (0–60000); zwiększyć, jeśli radio wstaje wolniej |
| `module_defaults` | wartości powyżej |
| `module_test 20000` | stały opór do pomiaru, najdłużej 10 minut; kończy `module_stop` |

Po zmianie `module_ohms` , `module_keys` lub `module_call` radio trzeba nauczyć przycisków od nowa.

Test potencjometru miernikiem (moduł na USB, KEY2 odłączony od radia, sondy na PA0 i GND): polecenie USB modułu `ohms 67000` ustawia dowolny opór od 4,9 do 100 kΩ na 10 minut, `stop` rozłącza. Gałka w tym czasie nie działa na moduł. Tolerancja układu to ±30%.

## Aktualizacja modułu

```sh
.venv/bin/python build_module.py
.venv/bin/python update_ble.py send --device module
```

Trwa ok. minuty i nie wymaga przycisku. Pliki są podpisane tym samym kluczem co dla keypada. Moduł ma dwa miejsca na program; nowy musi działać 10 s, inaczej wraca poprzedni. Przez USB: `.venv/bin/python build_module.py flash` (w razie kłopotu dwa szybkie kliknięcia RST). Pamięć: `firmware/RadioModule/FlashMap.h`.

Sprawdzone na sprzęcie: aktualizacja A→B i B→A, odrzucenie siedmiu błędnych plików, powrót po zawieszeniu programu (ok. 10 s), odrzucenie obcego polecenia, przejście gałki na iPhone'a i z powrotem. Testy: `tests/module_update_hardware.py`, `tests/module_stranger_hardware.py`.

## Elektronika (projekt, nic nie zlutowano)

Zadanie: moduł podaje na KEY2 radia Q8MAX taki opór do masy, jaki każe keypad. Przyciski 1, 2, 3 zostają przy iPhonie. Brak modułu = gałka steruje iPhone'em.

## Części

| Część | Rola | Uwagi |
|---|---|---|
| Seeed XIAO nRF52840 | mózg modułu | tylko Bluetooth LE, bez Wi-Fi |
| DFRobot DFR0520 (MCP42100, 2 × 100 kΩ) | opór na KEY2 | zasilać z 3V3, nie z 5 V |
| Pololu 2809 | nie używać w tym układzie | patrz niżej |
| Kabel USB z radia do USB-C | zasilanie i wspólna masa | do gniazda XIAO, więc bez diody i bez 220 µF |
| Kondensator 100 nF | filtr zasilania potencjometru | do dokupienia |

## Połączenia

| Skąd | Dokąd |
|---|---|
| Port USB radia | gniazdo USB-C XIAO (5 V i masa) |
| XIAO 3V3 / GND | DFR0520 VCC / GND, przy nich 100 nF |
| XIAO D8 (SCK) | SCK |
| XIAO D10 (MOSI) | SI |
| XIAO D3 | CS |
| Radio KEY2 | PA0 |
| PW0 i PB0 | połączone razem, do GND |
| SO, PA1, PB1, PW1 | niepodłączone |

Gdyby zamiast gniazda użyć pinu 5V, potrzebna jest dioda Schottky (np. 1N5817) anodą od strony radia.

Piny DFR0520 od góry, patrząc od strony układu, z napisem „Dual Digital Pot V1.0” na dole (odczytane ze zdjęcia płytki): z lewej SO, SCK, CS, SI, GND, VCC; z prawej PB1, PW1, PA1, PB0, PW0, PA0.

**KEY2 musi iść do PA0, nie do PW0.** W wyłączeniu programowym MCP42100 rozłącza zacisk A, a W zwiera z B. Tylko PA0 daje prawdziwe „przycisk puszczony”.

Opór = 100 kΩ × (256 − kod) / 256 + ok. 0,2 kΩ. Propozycja na start: głośniej kod 244 (ok. 4,9 kΩ), ciszej kod 218 (ok. 15 kΩ). Tolerancja układu to ±30%, co nie przeszkadza: radio uczy się tego egzemplarza. Prąd zacisku najwyżej 1 mA.

Ten sam układ pokazuje emulator w widoku „Okablowanie modułu” (KEY2 = 3,2 V w spoczynku, pomiar z 2026-12-26). KEY1 nie jest używany ani zmierzony; zostaje niepodłączony.

## Głośność jako opór

Tak samo jak w iPhonie: gałka ma 16 stopni, a ruch daje jedno ciągłe „przytrzymanie” głośniej lub ciszej.

| Stan KEY2 | Opór | Ramka SPI |
|---|---|---|
| puszczony | przerwa | `0x2100` |
| głośniej | ok. 4,9 kΩ | `0x11F4` |
| ciszej | ok. 15 kΩ | `0x11DA` |
| klawisz 1 przytrzymany | ok. 7,2 kΩ | `0x11EE` |
| klawisz 2 przytrzymany | ok. 10,3 kΩ | `0x11E6` |
| klawisz 3 przytrzymany | ok. 21,5 kΩ | `0x11C9` |
| ktoś dzwoni | ok. 33 kΩ | `0x11AC` |

Wartości rosną mniej więcej o połowę, żeby radio łatwo je odróżniało. Czy Q8MAX rozróżni wszystkie sześć, trzeba sprawdzić przy nauce.

Podczas kręcenia opór jest stały, bez przerw: 200 ms na krok i co najmniej do 300 ms po ostatnim ruchu. Zmiana kierunku rozłącza KEY2 na 100 ms. Liczba kroków na stopień gałki jest dobierana do skali radia (przy skali 0–30 raz jeden, raz dwa). Radio samo decyduje, jak szybko zmienia głośność przy przytrzymaniu, więc położenie gałki odpowiada głośności tylko w przybliżeniu; czasy trzeba dobrać w aucie poleceniem `module_times`. Liczbę stopni Q8MAX trzeba sprawdzić. Radio nie podaje swojej głośności; skręcenie gałki do zera, a potem na maksimum, wyrównuje obie. Przy skali 0–30 pełny obrót to 30 kroków, czyli ok. 6 s trzymania. Kod: `firmware/RadioModule/Key2Volume.h` i `libraries/PanelLink/src/PanelLink.h`, test: `tests/key2_volume_test.cpp`.

## Ograniczenia

- KEY2 w spoczynku musi mieć od 0 do 3,3 V względem masy modułu. Przy wyższym napięciu tego układu NIE podłączać.
- Zasilanie DFR0520 z 5 V nie rozwiązuje sprawy: stan wysoki SPI musiałby mieć 3,5 V, a XIAO daje 3,3 V.
- Po włączeniu MCP42100 ustawia na chwilę ok. 50 kΩ, zanim program go rozłączy. Radio reaguje tylko na nauczone opory (4,9–33 kΩ), więc nie jest potrzebny dodatkowy tranzystor. Z tego powodu `module_call` nie powinno być bliskie 50 kΩ. Naukę zaczynać dopiero, gdy moduł już działa, żeby radio nie zapamiętało tych 50 kΩ.
- Pololu 2809 po podaniu zasilania zwykle jest wyłączony i może sam się wyłączyć poniżej 4,5 V, więc moduł nie wstawałby razem z radiem. Strona produktu mówi o ochronie przed odwrotnym napięciem, a nie przed prądem wstecznym.

## Do zmierzenia przed lutowaniem

1. KEY2–GND w spoczynku: **3,2 V**, zmierzone 2026-12-26. Zostaje sprawdzić napięcie podczas włączania radia.
2. Nauka przycisków: `module_hold` z każdą z sześciu funkcji albo zwykłe rezystory 4,7, 6,8, 10, 15, 22 i 33 kΩ. Sprawdzić, czy radio odróżnia wszystkie.
3. Zasilanie jest z portu USB radia. Sprawdzić, czy port gaśnie razem z radiem i czy nie jest potrzebny do CarPlay. Jeśli gaśnie, a na KEY2 zostaje 3,2 V, potrzebne jest zabezpieczenie: napięcie na zacisku niezasilanego MCP42100 przekracza dopuszczalne VDD + 1 V.

Źródła: karta katalogowa Microchip DS11195C, wiki DFRobot DFR0520, strona Pololu 2809, wiki Seeed XIAO nRF52840.
