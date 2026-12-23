# Moduł radia: elektronika (projekt, nic nie zlutowano)

Zadanie: gdy keypad wyśle „głośniej” lub „ciszej”, moduł na ok. 0,1 s podaje na KEY1 radia Q8MAX odpowiedni opór do masy. Przyciski 1, 2, 3 zostają przy iPhonie. Brak modułu = gałka steruje iPhone'em.

## Części

| Część | Rola | Uwagi |
|---|---|---|
| Seeed XIAO nRF52840 | mózg modułu | tylko Bluetooth LE, bez Wi-Fi, więc szkic ESP-NOW odpada |
| DFRobot DFR0520 (MCP42100, 2 × 100 kΩ) | opór na KEY1 | zasilać z 3V3, nie z 5 V |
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
| Radio KEY1 | PA0 |
| PW0 i PB0 | połączone razem, do GND |
| SO, PA1, PB1, PW1 | niepodłączone |

Gdyby zamiast gniazda użyć pinu 5V, potrzebna jest dioda Schottky (np. 1N5817) anodą od strony radia.

**KEY1 musi iść do PA0, nie do PW0.** W wyłączeniu programowym MCP42100 rozłącza zacisk A, a W zwiera z B. Tylko PA0 daje prawdziwe „przycisk puszczony”.

Opór = 100 kΩ × (256 − kod) / 256 + ok. 0,2 kΩ. Propozycja na start: głośniej kod 244 (ok. 4,9 kΩ), ciszej kod 218 (ok. 15 kΩ). Tolerancja układu to ±30%, co nie przeszkadza: radio uczy się tego egzemplarza. Prąd zacisku najwyżej 1 mA.

Ten sam układ pokazuje emulator w widoku „Okablowanie modułu” (założenie: KEY1 = 3,3 V, jeszcze niezmierzone). Przy ok. 5 V na KEY1 potencjometru nie podłączać; zamiast niego dwa tranzystory NPN z rezystorami 4,7 kΩ i 15 kΩ z KEY1 do masy.

## Głośność jako opór

Tak samo jak w iPhonie: gałka ma 16 stopni, a każdy ruch to krótkie „wciśnięcia” głośniej lub ciszej.

| Stan KEY1 | Opór | Ramka SPI |
|---|---|---|
| puszczony | przerwa | `0x2100` |
| głośniej | ok. 4,9 kΩ | `0x11F4` |
| ciszej | ok. 15 kΩ | `0x11DA` |

Jedno wciśnięcie: 100 ms oporu i 100 ms przerwy. Liczba wciśnięć na stopień gałki jest dobierana do skali radia, żeby pełny obrót dawał pełny zakres (przy skali 0–30 raz jedno, raz dwa). Liczbę stopni Q8MAX trzeba sprawdzić. Radio nie podaje swojej głośności; skręcenie gałki do zera, a potem na maksimum, wyrównuje obie. Przy skali 0–30 pełny obrót to 30 wciśnięć, czyli ok. 6 s. Kod: `firmware/RadioModule/Key1Volume.h`, test: `tests/key1_volume_test.cpp`.

## Ograniczenia

- KEY1 w spoczynku musi mieć od 0 do 3,3 V względem masy modułu. Przy wyższym napięciu tego układu NIE podłączać.
- Zasilanie DFR0520 z 5 V nie rozwiązuje sprawy: stan wysoki SPI musiałby mieć 3,5 V, a XIAO daje 3,3 V.
- Po włączeniu MCP42100 ustawia na chwilę ok. 50 kΩ, zanim program go rozłączy. Radio reaguje tylko na nauczone opory (4,9 i 15 kΩ), więc nie jest potrzebny dodatkowy tranzystor. Naukę zaczynać dopiero, gdy moduł już działa, żeby radio nie zapamiętało tych 50 kΩ.
- Pololu 2809 po podaniu zasilania zwykle jest wyłączony i może sam się wyłączyć poniżej 4,5 V, więc moduł nie wstawałby razem z radiem. Strona produktu mówi o ochronie przed odwrotnym napięciem, a nie przed prądem wstecznym.

## Do zmierzenia przed lutowaniem

1. Napięcie KEY1–GND w spoczynku przy włączonym radiu, także przy uruchamianiu.
2. Nauka przycisków zwykłymi rezystorami: 4,7 kΩ = głośniej, 15 kΩ = ciszej. Po nauce można dla pewności sprawdzić 47 kΩ: radio nie powinno reagować.
3. Zasilanie jest z portu USB radia. Sprawdzić, czy port gaśnie razem z radiem i czy nie jest potrzebny do CarPlay.

## Do zrobienia w oprogramowaniu

Tryb nauki: moduł trzyma wybrany opór przez kilka sekund, żeby radio zdążyło go zapamiętać.

Szkice `firmware/RadioModule` i `libraries/PanelLink` są dla ESP32-C6 i ESP-NOW; dla nRF52840 trzeba je napisać od nowa na Bluetooth LE. Keypad obsługuje dwa połączenia, więc moduł może być drugim obok iPhone'a. Aktywne połączenie z modułem jest też sygnałem „moduł wykryty”. Dodanie usługi do keypada może wymagać ponownego parowania iPhone'a.

Źródła: karta katalogowa Microchip DS11195C, wiki DFRobot DFR0520, strona Pololu 2809, wiki Seeed XIAO nRF52840.
