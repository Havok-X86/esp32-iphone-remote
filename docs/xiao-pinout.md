# Pinout panelu — Seeed Studio XIAO ESP32-C6

## Przypisanie

Używaj oznaczeń **D0–D5 nadrukowanych na XIAO**, nie numerów nóżek samego układu ESP32. Szczególnie **D3 = GPIO21, a nie GPIO3**.

| Element | Pin XIAO | GPIO ESP32-C6 | Połączenie / rola |
|---|---|---|---|
| B100K — suwak | D0 / A0 | GPIO0 | Wejście analogowe głośności iPhone'a |
| Przełącznik 1 | D1 | GPIO1 | Suchy styk zwierający wejście do GND |
| Przełącznik 2 | D2 | GPIO2 | Suchy styk zwierający wejście do GND |
| Przełącznik 3 | D3 | GPIO21 | Suchy styk zwierający wejście do GND |
| Lampka LED 1 | D4 | GPIO22 | Wyjście cyfrowe wł./wył. sterujące tranzystorem, nie zasilanie lampki |
| Lampka LED 2 | D5 | GPIO23 | Wyjście cyfrowe wł./wył. sterujące tranzystorem, nie zasilanie lampki |
| Wspólna masa | GND | — | Masa styków i potencjometru |
| Potencjometr — koniec ścieżki | 3V3 | — | Wyłącznie regulowane 3,3 V z XIAO |
| Aktualizacje / zasilanie testowe | USB-C | — | Kabel USB z transmisją danych |

D6–D10 pozostają wolne. Nie używamy pinów USB, BOOT, wbudowanej lampki ani sterowania przełącznikiem anteny. Przypisanie zostało sprawdzone z oficjalną tabelą Seeed i `variants/XIAO_ESP32C6/pins_arduino.h`.

## Trzy przełączniki

Dla styków bez napięcia:

```text
D1 ───── styk SW1 ───── GND
D2 ───── styk SW2 ───── GND
D3 ───── styk SW3 ───── GND
```

Docelowe wejścia pracują jako `INPUT_PULLUP`, więc zwarcie oznacza stan aktywny. Nie podawaj na styki ani GPIO napięcia 5 V/12 V. Dla przełącznika trójkońcówkowego trzeba zidentyfikować COM oraz właściwy styk; nie zgadywać położenia COM. Jeżeli przełącznik ma własne podświetlenie lub więcej wyprowadzeń, obwód lampki jest oddzielnym zagadnieniem.

Funkcje muzyczne SW1/SW2/SW3 nadal nie zostały ustalone; samo podłączenie nie nadaje im automatycznie znaczenia pauza/next/prev.

## B100K — głośność iPhone'a

Połączenie zgodne z przykładem potencjometru producenta XIAO, z filtrowaniem przy ADC:

```text
3V3 ───── jeden koniec ścieżki B100K
GND ───── drugi koniec ścieżki B100K

suwak B100K ── 1 kΩ ──┬── D0 / A0
                       │
                     100 nF
                       │
                      GND
```

- Końce ścieżki i suwak identyfikuj według rzeczywistego elementu lub pomiarem przy odłączonym zasilaniu, a nie tylko założeniem „środkowa nóżka”.
- Rezystor 1 kΩ jest szeregowy na sygnale; kondensator ceramiczny 100 nF łączy się z D0 do GND, możliwie blisko płytki. Kondensator nie jest włączony szeregowo.
- Zasilaj potencjometr wyłącznie z **3V3**, nie z 5V ani instalacji samochodowej. Seeed pokazuje dla tej płytki zasilanie potencjometru z 3,3 V, a Espressif podaje zakres ADC C6 do 3,3 V.
- B100K ma wysoką impedancję; przewody powinny być krótkie, filtr pomaga, a ostateczna jakość odczytu wymaga testu z tym elementem. Jeśli odczyt będzie niestabilny mimo filtracji, może być potrzebne dodatkowe dopasowanie/bufor.
- Kierunek obrotu można odwrócić później w firmware. Docelowa gałka steruje głośnością iPhone'a, nie jasnością lampek.

**W wersji 1.3.1 ruch gałki nie wysyła jeszcze automatycznie komend BLE.** Istnieją filtrowanie i diagnostyka; nadal trzeba wdrożyć zachowanie względnych komend głośności, start bez skoku głośności i ponowną synchronizację po zmianie głośności z telefonu.

## Obie białe lampki

Docelowe zachowanie zapisane w projekcie:

- świecą stale i równocześnie;
- migają razem podczas połączenia przychodzącego;
- tylko białe światło, **stała jasność — bez regulacji** (decyzja użytkownika).

**D4 i D5 to przypisane sygnały sterujące. Ostateczny obwód zasilania lampek jest jeszcze nieustalony.**

- Dla gołych LED potrzebne jest osobne ograniczenie prądu każdej diody, dobrane do jej parametrów i możliwości GPIO.
- Dla gotowych lampek na inne napięcie potrzebne jest odpowiednie zasilanie i stopień sterujący, np. tranzystorowy, dobrany do prądu i napięcia.
- Nie łącz D4 i D5 ze sobą, nawet jeśli obie lampki mają pracować identycznie. Synchronizacja ma być w programie.
- Nie podłączaj lampek 12 V bezpośrednio do GPIO. Nie dobieramy rezystorów ani tranzystorów bez danych lampek.

Rozpoznawanie połączenia przychodzącego i miganie są wymaganiami docelowymi, nie gotowymi funkcjami firmware 1.3.1. Regulacji jasności nie będzie.

Zalecany stopień sterujący (osobny dla każdej lampki), logic-level N-MOSFET np. AO3400A:

```text
3V3 ── 22 Ω (start; dobrać pomiarem) ── LED biała ── Dren
D4/D5 ── 100 Ω ── Bramka;  Bramka ── 100 kΩ ── GND
Źródło ── GND (wspólna masa z XIAO)
```

## Stan konfiguracji i zamknięcie obudowy

W `PanelConfig.h` zapisano powyższe piny i `pinMapConfirmed=true`. `enabled=false` pozostaje celowo: nie skonfigurowano jeszcze obwodu lampek i funkcji panelu. Firmware z mapą 1.3.1 nie uruchamia fizycznych wyjść ani automatycznych akcji.

Można przygotować okablowanie styków i potencjometru według funkcji powyżej. **Nie zalecam ostatecznego zamknięcia obudowy przed testem połączeń, zidentyfikowaniem lampek i sprawdzeniem działania fizycznego panelu.** Zachowaj dostęp do USB-C z liniami danych, BOOT i RESET. Nie doprowadzaj 12 V do XIAO; na czas montażu odłącz zasilanie.

Nie ma jeszcze kompletnego, zweryfikowanego schematu zasilania obu lampek.

## Źródła

- Seeed Studio, Getting Started with XIAO ESP32C6, tabela Pin Map: https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/
- Seeed Studio, Pin Multiplexing / przykład potencjometru na A0: https://wiki.seeedstudio.com/xiao_pin_multiplexing_esp32c6/
- Espressif, porównanie ADC — C6 ma zakres 0–3300 mV: https://developer.espressif.com/blog/2025/08/adc-performance/
- Espressif, ograniczanie szumu ADC (kondensator / multisampling): https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/adc/adc_calibration.html
- Lokalny oficjalny wariant Arduino: `hardware/espressif/esp32/variants/XIAO_ESP32C6/pins_arduino.h`.


## Zasilanie całego panelu: wyłącznie 3,3 V

Decyzja użytkownika: wszystkie elementy (B100K, przełączniki, obie białe lampki) pracują z szyny **3V3 XIAO**. Biała dioda ma spadek ok. 2,8–3,2 V, więc przy 3,3 V zapas jest mały: prąd i jasność silnie zależą od egzemplarza. Rezystor 22 Ω to wartość startowa — zmierzyć prąd (cel ≤15 mA na lampkę) i ewentualnie skorygować. Gotowe moduły LED oznaczone 3,3 V z wbudowanym rezystorem podłącza się bez dodatkowego rezystora.


## Wersja uproszczona (wybrana): lampki bezpośrednio na pinach

```text
D4 ── 33 Ω ── LED1 (+ → −) ── GND
D5 ── 33 Ω ── LED2 (+ → −) ── GND
```
Bez tranzystorów. Prąd przy 3,3 V ok. 5–10 mA na diodę (zależnie od spadku napięcia diody) — świeci jak kontrolka. Nie zmniejszać rezystora poniżej 33 Ω.

Lampki to zwykłe białe diody 5 mm (zestaw Arduino), montowane wewnątrz jako podświetlenie klawiszy. Nie używać rezystorów 220 Ω z zestawu — przy 3,3 V dioda prawie nie świeci. Zostaje 33 Ω.

## Stan po lutowaniu (firmware 1.5.0)

Test na żywo (`build/live-test-1.json`): SW1/D1 = następny utwór, SW2/D2 = pauza/odtwarzanie, SW3/D3 = poprzedni. Gałka: lewo = 0, prawo ≈ 3232 (nie 4095) — firmware skaluje 3200 jako pełny zakres. Gałka wysyła względne kroki głośności iPhone'a (16 kroków, histereza, bez skoku przy starcie, bez kolejkowania przy rozłączeniu). Diody jeszcze niewlutowane.

Firmware 1.5.1: kierunek gałki odwrócony programowo na prośbę użytkownika (bez zmian w lutowaniu).

## Firmware 1.6.0: trzecia lampka

| Lampka LED 3 | D8 | GPIO19 | 33 Ω → dioda (+) → (−) GND, działa identycznie jak LED1/LED2 |

Wolne zostają D6, D7, D9, D10.

## Firmware 1.6.1: podświetlenie klawiszy

LED1 (D4) = cofanie (SW3), LED2 (D5) = pauza (SW2), LED3 (D8) = następny (SW1, założenie). Po wciśnięciu klawisza jego lampka migocze dokładnie 3 razy (3 × 100 ms zgaszona / 100 ms zapalona, łącznie 0,6 s), potem wraca do stałego świecenia. Miganie połączenia przychodzącego ma pierwszeństwo.

Firmware 1.6.3: 3 mignięcia są potwierdzeniem — pojawiają się tylko, gdy polecenie zostało faktycznie wysłane do iPhone'a. Brak mignięcia = iPhone niepołączony lub polecenie odrzucone.

## Firmware 1.7.0: synchronizacja głośności z gałką

Pozycja gałki jest nadrzędna. Po każdym połączeniu iPhone'a (albo poleceniem USB `knobsync`) ESP ścisza iPhone'a 16 krokami do zera, a potem podgłaśnia do poziomu gałki (0–16), ok. 150 ms na krok. Ruch gałki w trakcie jest uwzględniany. Potem działa zwykła regulacja krokami.
