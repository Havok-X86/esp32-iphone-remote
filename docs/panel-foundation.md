# Panel mechaniczny — fundament firmware 1.3.0

**Aktualizacja 1.3.1:** płytka to Seeed Studio XIAO ESP32-C6; B100K jest przeznaczony do głośności iPhone’a. Piny są już przypisane, lecz sprzęt pozostaje wyłączony. Aktualna mapa i połączenia: `xiao-pinout.md`; wcześniejsze fragmenty o nieprzypisanych pinach opisują stan wersji 1.3.0. Wymagania dla lampek: wspólne stałe świecenie, miganie przy rozmowie przychodzącej, niezależna regulacja jasności. Obwód lampek i te funkcje nie są jeszcze uruchomione.

## Założony zestaw

- 3 mechaniczne przełączniki; nie ustalono jeszcze, czy chwilowe, czy bistabilne, ani jakie mają pełnić funkcje.
- 2 białe lampki LED; nie ustalono napięcia, prądu ani tego, czy są to gołe diody, czy gotowe lampki panelowe.
- Potencjometr z oznaczeniem B100K; nominalnie 100 kΩ, w typowym oznaczeniu B charakterystyka liniowa. Dokładny typ i wyprowadzenia trzeba potwierdzić na elemencie.
- Zamknięta obudowa z dostępnym USB do aktualizacji oraz drogą awaryjnego dostępu do BOOT/RESET.

## Co działa w kodzie

### Trzy przełączniki

`PanelModel.h` śledzi trzy niezależne stany. Zmiana jest przyjmowana po 30 ms stabilności, osobno dla każdego kanału. Emitowane są oba zbocza, więc model nadaje się jako baza zarówno dla przycisków chwilowych, jak i przełączników bistabilnych. Początkowy stan po uruchomieniu jest zapamiętywany bez sztucznego zdarzenia.

Zdarzenia nie mają jeszcze przypisanych funkcji odtwarzania. Na tym etapie przełączenie styku nie pauzuje muzyki i nie zmienia głośności.

### Potencjometr

Odczyt ADC jest jawnie ustawiony na 12 bitów. Model filtruje osiem próbek, ma martwą strefę 32 jednostek ADC i pokazuje wartość surową, filtrowaną oraz umowny procent zakresu. Pierwszy odczyt ustala pozycję początkową bez zdarzenia. Nominalny interwał próbkowania wynosi 5 ms, bez dodatkowego blokującego oczekiwania na stabilizację styków.

Procent potencjometru **nie jest odczytem poziomu głośności iPhone'a**. Nie zaimplementowano jeszcze zamiany ruchu gałki na komendy głośności; trzeba zdecydować o zachowaniu gałki po restarcie i zmianach głośności wykonywanych inną drogą. BLE HID wysyła względne naciśnięcia, a nie odczyt bieżącej głośności telefonu.

### Dwie lampki LED

Są dwa niezależne logiczne wyjścia on/off. Polaryzacja sprzętowa jest konfigurowalna. Nie narzucono znaczenia lampek i nie włączono żadnego fizycznego pinu. Podgląd `leds: [true, true]` w symulacji oznacza tylko stan logiczny, nie potwierdzenie świecenia prawdziwych diod.

### Warstwa sprzętowa

`PanelConfig.h` jest źródłem konfiguracji pinów firmware. Domyślnie:

- `enabled = false`;
- `pinMapConfirmed = false`;
- wszystkie trzy wejścia, oba wyjścia i pin ADC mają wartość `-1` (nieprzypisane).

`PanelController.h` sprawdza kompletność i unikalność mapy, możliwości GPIO i kanału ADC przed konfiguracją pinów. Odrzuca użycie pinów natywnego USB Serial/JTAG, aby nie odebrać drogi aktualizacji. Docelowa mapa nadal wymaga sprawdzenia konkretnej płytki, pinów zastrzeżonych dla jej pamięci i stanu pinów startowych — walidacja programowa nie zastępuje schematu płytki.

Nie ma komendy USB przypadkowo odblokowującej fizyczne GPIO. Aktywacja wymaga świadomej zmiany potwierdzonej konfiguracji i ponownego zbudowania firmware.

## Diagnostyka i symulacja przez USB

```sh
cd esp32-iphone-remote
.venv/bin/python remote.py panel
.venv/bin/python remote.py panel_sim 0 2048
.venv/bin/python remote.py panel_sim 1 2048
.venv/bin/python remote.py panel_sim 7 3072
.venv/bin/python remote.py panel_led 1 1
.venv/bin/python remote.py panel_led 2 1
.venv/bin/python remote.py panel
.venv/bin/python remote.py panel_led 1 0
.venv/bin/python remote.py panel_led 2 0
.venv/bin/python remote.py panel_sim_off
```

`panel_sim MASK ADC`: maska 0–7 ma trzy bity odpowiadające SW1, SW2, SW3, a ADC przyjmuje 0–4095. Przykładowo 0 oznacza brak aktywnych przełączników, 1 tylko SW1, a 7 wszystkie trzy. Stany są przetwarzane przez ten sam model drgań styków i filtra, który obsłuży rzeczywiste wejścia.

`panel_led LED STATE`: LED 1 lub 2, stan 0 albo 1. Przy wyłączonym sprzęcie zmienia tylko stan logiczny.

`panel_sim_off` kończy symulację i resetuje bazowy stan wejść, żeby następne włączenie nie generowało przypadkowych zboczy.

Żadna komenda panelu i żadne zdarzenie jego modelu nie wywołują obecnie wysyłania klawiszy BLE. Zwykłe komendy USB `volup`, `voldown`, `mute`, `play`, `pause` itd. pozostają aktywne i kierowane do iPhone'a zgodnie z wersją 1.2.0.

## Co przetestowano

- Testy hostowe: trzy kanały, drgania styków, oba zbocza, stany początkowe, przepełnienie zegara, filtr i zakres ADC, pojemność bufora zdarzeń, błędne komendy i powtarzające się piny.
- Zbudowano firmware dla ESP32-C6 i wgrano samą aplikację pod `0x10000`, z weryfikacją hasha przez esptool.
- Na rzeczywistej płytce wykonano symulację przełączników, zmian ADC i logicznych LED, test odrzucania błędnych wejść oraz sprzątanie stanu.
- Licznik wysłanych klawiszy BLE nie zmienił się podczas testu panelu; iPhone był nadal połączony, szyfrowany i subskrybował HID.

Wynik: `panel-validation.json`. **Nie przetestowano fizycznych przełączników, lampek ani potencjometru**, ponieważ nie mają jeszcze potwierdzonego okablowania.

```sh
.venv/bin/python tests/run_unit_tests.py
.venv/bin/python tests/panel_hardware.py
```

## Przed fizycznym podłączeniem

1. Potwierdzić model i pinout płytki ESP32-C6, najlepiej ze zdjęcia obu stron.
2. Ustalić typ styków i funkcje trzech przełączników. Proponowany kierunek to suche styki i wejścia z rezystorami podciągającymi; nie doprowadzać napięcia instalacji auta do GPIO.
3. Zidentyfikować lampki. Gołe LED wymagają ograniczenia prądu; lampki na inne napięcie wymagają odpowiedniego stopnia sterującego. Nie podłączać lampek 12 V bezpośrednio do GPIO.
4. Potwierdzić wyprowadzenia B100K oraz dopasowanie napięcia suwaka do zakresu ADC konkretnego C6. Dopuszczalne napięcie na pinie i liniowy zakres pomiarowy ADC nie są tym samym; nie zakładać, że całe 0–3,3 V będzie mierzone liniowo.
5. Uwzględnić wysoką impedancję potencjometru 100 kΩ, ewentualne buforowanie i filtrację. Espressif zaleca dla ograniczenia szumu rozważenie kondensatora przy wejściu ADC (przykładowo 100 nF) i uśredniania próbek. Ostateczne elementy obwodu trzeba dobrać po sprawdzeniu komponentów.
6. Zapewnić odpowiednie, chronione zasilanie; nie podłączać ESP bezpośrednio do instalacji samochodowej.

Nie ma jeszcze gotowego schematu wykonawczego ani instrukcji połączenia konkretnych pinów.

## Źródła techniczne

- Espressif Arduino ADC API: https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html
- Espressif ESP32-C6 ADC calibration/noise: https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/adc/adc_calibration.html
- Przykład oznaczenia B100K producenta Taiwan Alpha: https://www.taiwanalpha.com/downloads?id=99&target=products
