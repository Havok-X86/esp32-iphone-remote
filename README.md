# ESP32-C6 — sterownik BLE iPhone + Q8MAX

![Keypad z trzema klawiszami i gałką, nad nim moduł radia na płytce uniwersalnej](docs/images/keypad-i-modul.jpg)

## Emulator połączeń

Tylko do użycia z Claude Code: poproś „otwórz emulator”. Claude uruchamia go z `.claude/launch.json` w swoim panelu przeglądarki.

Pokazuje na żywo keypad i moduł radia podłączone przez USB: przyciski, gałkę, jasność lampek oraz utwór i głośność z iPhone'a. Działa tylko na tym komputerze (127.0.0.1). Zamknij kartę emulatora przed wgrywaniem firmware przez USB, parowaniem modułu albo użyciem `remote.py`, bo porty USB są wtedy zajęte. Aktualizacji przez Bluetooth to nie dotyczy.

- **Okablowanie**: schemat keypada. Przewody na żywo to układ wzorcowy, bo keypad nie potrafi ich zbadać.
- **Moduł radia** (XIAO nRF52840, program 1.1.0): działa i łączy się z keypadem, bez elektroniki przy KEY2. Budowanie, parowanie i aktualizacje: `docs/radio-module.md`.
- **Okablowanie modułu**: projekt modułu radia dla KEY2, na którym zmierzono 3,2 V. Na liście „Podłączone” albo dwoma kliknięciami przewodu zaznaczasz ręcznie, które ścieżki są już zrobione; zaznaczenia zapisują się w przeglądarce emulatora. Opis: `docs/radio-module.md`.
- **Lutowanie**: płytka uniwersalna 24 × 10 otworów z częściami ułożonymi jak na zdjęciu, spód (odbicie lustrzane) i góra. Prowadzi krok po kroku: trasa, rodzaj i długość drutu, pomiar kontrolny. Lista zlutowanych kroków jest osobna. Plan sprawdza `tests/test_solder_plan.py`.
- **Urządzenia**: relacje komputer, keypad, iPhone i przesyłane dane. Na żywo moduł radia jest prawdziwy: przez USB podaje stan, wersję i każde wciśnięcie KEY2, a bez kabla emulator wie o nim tyle, ile powie keypad. Radio (przerywana ramka) to nadal atrapa ze zmyśloną głośnością. Zasada głośności: gdy keypad wykryje moduł radia, gałka steruje radiem, a gdy go nie ma, iPhone'em. Kliknięcia przycisków 1, 2, 3 zawsze sterują iPhone'em. CarPlay między iPhone'em a radiem to koncepcja: istnieje tylko w emulatorze.
- **Prawdziwy keypad** wyłączony: symulacja z edycją połączeń. To uproszczony model, a nie uruchomiony firmware.

Nowe części dodaje się w `TYPES`, urządzenia w `DEVS`, a ich połączenia w `LANES` w `emulator/index.html`.

## Aktualny firmware 1.18.0

Nowości (z modułem radia, szczegóły w `docs/radio-module.md`): gdy ktoś dzwoni na iPhone'a, KEY2 dostaje osobny opór 33 kΩ. Przytrzymanie klawisza 1, 2 lub 3 (0,6 s) wysyła do radia osobny opór dla każdego z nich, a kliknięcie nadal steruje iPhone'em i działa po puszczeniu klawisza. Po połączeniu z modułem keypad ustawia głośność radia na poziom gałki.

Połączenie, które dzwoni na iPhonie 5 s, keypad odrzuca. Dotyczy każdego dzwoniącego, zawsze gdy keypad jest połączony. Odebranego wcześniej połączenia nie rusza. Keypad nie odczytuje numeru ani nazwy. iPhone musi zezwolić keypadowi na powiadomienia systemowe (Ustawienia > Bluetooth > (i) przy keypadzie). Stan: polecenie `calls`. Dostęp do połączeń na iPhonie działa (`ready`); samego odrzucenia nie sprawdzono jeszcze prawdziwym telefonem.

Aktualizacje po BLE z komputera, animacja lampek bez połączenia i reset telefonów przyciskiem: `docs/ble-update.md`. Pinout i zachowanie panelu: `docs/xiao-pinout.md`. Budowanie: `.venv/bin/python build.py`. Poniższe sekcje opisują starsze wersje; ich polecenia budowania i wgrywania są nieaktualne.

## Firmware 1.3.1 — pinout XIAO ESP32-C6

Potwierdzono płytkę Seeed Studio XIAO ESP32-C6 i zapisano mapę: B100K D0/GPIO0 (głośność iPhone’a), SW1 D1/GPIO1, SW2 D2/GPIO2, SW3 D3/GPIO21, wyjścia sterujące LED1 D4/GPIO22 i LED2 D5/GPIO23. Mapa jest potwierdzona, ale fizyczne GPIO pozostają wyłączone do ustalenia obwodu lampek. Instrukcja: `docs/xiao-pinout.md`. Wgrano aktualizację aplikacji 1.3.1 z zachowaniem parowania; testy modelu i symulacji przeszły.

## Fundament panelu dodany w wersji 1.3.0

Dodano obsługę trzech stanów przełączników z eliminacją drgań styków, filtrowanego potencjometru oraz dwóch logicznych wyjść LED. Fizyczne GPIO są wyłączone; od wersji 1.3.1 piny są przypisane według instrukcji XIAO. Panel nie generuje automatycznie żadnych klawiszy BLE; jego funkcje użytkowe czekają na ustalenie.

Nowe komendy USB: `panel`, `panel_sim MASK ADC`, `panel_sim_off`, `panel_led LED STATE`. Specyfikacja założeń: `panel-spec.json`; opis i ograniczenia: `docs/panel-foundation.md`; wynik testu symulacji na realnej płytce: `panel-validation.json`. Firmware zbudowano, wgrano z weryfikacją hasha i przetestowano bez fizycznych komponentów. Po testach wyłączono symulację i oba logiczne LED-y.

## Zachowane sterowanie iPhonem z wersji 1.2.0

Na życzenie użytkownika przywrócono kierowanie głośności i wyciszenia na iPhone'a. Wszystkie obsługiwane przyciski (`toggle`, `play`, `pause`, `stop`, `next`, `prev`, `volup`, `voldown`, `mute`) trafiają teraz wyłącznie do przypisanego telefonu. Połączenie z Q8MAX nie jest potrzebne. Obsługa dwóch połączeń i zapisane role pozostają dostępne, ale radio nie otrzymuje aktualnie żadnych komend. Poniższy opis rozdzielonego sterowania wersji 1.1.0 jest historyczny.

Aktualizację aplikacji wgrano bez kasowania NVS; iPhone połączył się ponownie z zachowanym parowaniem. Test realnej płytki potwierdził wysłanie `voldown` i `volup` do celu `phone` (`iphone-volume-restore-test.json`); efekt słyszalny wymaga obserwacji użytkownika.

## Docelowe wykonanie panelu i serwis

Założenie użytkownika: panel docelowo w zamkniętej obudowie, a późniejsze aktualizacje ESP32-C6 przez USB. Interpretacja dotyczy fizycznej obudowy panelu, nie zamykania aplikacji.

- Wyprowadzić dostępne gniazdo USB z liniami danych, nie tylko zasilaniem. Aktualizacje USB na tej konkretnej płytce zostały już wykonane i zweryfikowane.
- Zachować możliwość awaryjnego dostępu do BOOT i RESET/EN, np. przez otwór serwisowy albo otwieraną obudowę; nie zamykać płytki nieodwracalnie bez drogi odzyskiwania.
- Przy zwykłych aktualizacjach używać obrazu aplikacji pod adresem `0x10000`, zgodnie z obecną tablicą partycji, żeby nie kasować parowań i ustawień NVS. Zmiana układu partycji wymaga osobnej procedury.
- Mechaniczne zamknięcie obudowy nie jest potwierdzeniem ukończenia integracji radia. Bezprzewodowe sterowanie głośnością Q8MAX pozostaje niezweryfikowane.

## Ograniczenie radia i dalszy kierunek integracji

Użytkownik zgłosił, że Q8MAX nie pozwala z własnego menu parować dodatkowych urządzeń Bluetooth. Opis wariantu BLE poniżej dokumentuje możliwości firmware, ale nie stanowi potwierdzonej drogi połączenia z tym radiem. Rozważany kolejny wariant to BLE do iPhone'a oraz Wi-Fi przez hotspot i aplikacja odbiorcza na Q8MAX. Aplikacji APK ani tej komunikacji Wi-Fi jeszcze nie zbudowano; trzeba sprawdzić możliwość instalacji APK, faktyczny wpływ API głośności na Q8MAX/Zlink i współpracę hotspotu z CarPlay.

## Historyczny wariant rozdzielony: wersja 1.1.0

- Nazwa BLE: **C6-iPhone-Pilot** (pozostawiona, żeby zachować istniejące parowanie).
- Do **dwóch równoczesnych połączeń BLE**. Po podłączeniu pierwszego hosta ESP nadal się rozgłasza. Przy dwóch kończy rozgłaszanie; po zwolnieniu miejsca wznawia je.
- **iPhone:** wyłącznie odtwarzanie (`toggle`, `play`, `pause`, `stop`, `next`, `prev`).
- **Q8MAX:** wyłącznie głośność i wyciszenie (`volup`, `voldown`, `mute`).
- **Brak zastępczego kierowania komend:** jeżeli radio jest nieprzypisane albo rozłączone, jego komendy są odrzucane; nigdy nie trafiają na iPhone'a.
- Przypisania ról są jawne i zapisywane w NVS. Urządzenia rozpoznawane są po rozwiązanym adresie tożsamości BLE, nie chwilowym prywatnym adresie telefonu ani kolejności połączeń.
- Płytka nie usypia się i nie wysyła automatycznych klawiszy. Program nie steruje pinami.

## Co zostało zweryfikowane

1. Wersja 1.0.0: użytkownik potwierdził efekty wszystkich ośmiu komend podczas bezpośredniego testu na iPhonie (`iphone-media-test.json`). To był test bazowy przed rozdzieleniem głośności.
2. Wersja 1.1.0: kompilacja, wgranie i weryfikacja hasha obrazu; odpowiedzi realnej płytki przez USB.
3. Dwa równoczesne fizyczne połączenia BLE: iPhone jako szyfrowany, subskrybujący host oraz Mac jako tymczasowy drugi central. Mac nie był przypisany do roli radia i nie otrzymał klawiszy. Test nie potwierdza dwóch szyfrowanych hostów HID ani zgodności Q8MAX.
4. Komendy głośności i mute bez skonfigurowanego radia są odrzucane bez zmiany licznika wysłanych klawiszy. Nie da się przypisać już przypisanego iPhone'a do roli radia.
5. Po odłączeniu testowego Maca iPhone pozostał połączony; wolne miejsce jest znów reklamowane (`dual-connection-test.json`).

**Q8MAX nie zostało jeszcze sparowane przez BLE HID i jego zgodność z tym profilem jest niepotwierdzona.** ESP32-C6 nie obsługuje Bluetooth Classic/AVRCP. Samo klasyczne połączenie audio Q8MAX nie wystarczy do tej metody.

## Przypisanie odbiorników

Zostaw ESP zasilane przez USB z Maca. iPhone jest już zapisany jako `phone`.

1. Przy połączonym iPhonie wyszukaj na Q8MAX **C6-iPhone-Pilot** i spróbuj sparować jako urządzenie HID/BLE.
2. Sprawdź połączenia:

```sh
cd esp32-iphone-remote
.venv/bin/python remote.py peers
```

3. Dopiero po udanym, szyfrowanym połączeniu drugiego hosta przypisz go do radia:

```sh
.venv/bin/python remote.py bindradio
.venv/bin/python remote.py status
```

`bindradio` wybiera jedynego szyfrowanego odbiornika, który nie jest już iPhone'em. Przy niejednoznaczności lub braku kandydata odrzuca operację. Nie przypisuj Maca testowego do radia.

`bindphone` służy do analogicznego jawnego przypisania telefonu; w tym urządzeniu zostało już wykonane i zapisane. Dane klasycznego Bluetooth Q8MAX zapisane są w `device-config.json`; nie są dowodem zgodności BLE ani automatycznie używanym adresem docelowym HID.

## Komendy

```sh
.venv/bin/python remote.py status
.venv/bin/python remote.py peers
.venv/bin/python remote.py toggle
.venv/bin/python remote.py pause
.venv/bin/python remote.py play
.venv/bin/python remote.py next
.venv/bin/python remote.py prev
.venv/bin/python remote.py voldown
.venv/bin/python remote.py volup
.venv/bin/python remote.py mute
```

Każde naciśnięcie jest zwalniane po 60 ms; głośność zmienia się jednym krótkim naciśnięciem. Wysyłane są powiadomienia tylko do wybranego uchwytu połączenia, nie broadcast. Brak szyfrowania lub subskrypcji HID blokuje komendę. Potwierdzenie `sent` nie zastępuje obserwacji efektu na odbiorniku.

`run_media_test.py` w wersji 1.2.0 wymaga tylko przypisanego, szyfrowanego iPhone'a z subskrypcją HID. Wszystkie komendy sekwencji, w tym głośność i mute, wysyła do telefonu. Wyniki zapisuje osobno w `audio-system-test.json`, zachowując historyczne potwierdzenie testu iPhone'a.

## Budowanie i wgrywanie

Oficjalny Arduino-ESP32 **4.0.0**, lokalny zestaw narzędzi dla C6. Archiwa zweryfikowano SHA-256 według indeksu Espressif. Nie zmieniono globalnej konfiguracji Arduino IDE.

Zwykła aktualizacja aplikacji, zachowująca NVS i parowania:

```sh
python3 build.py
toolchain/esptool_py/esptool --chip esp32c6 --port /dev/cu.usbmodem1101 --baud 460800 write-flash 0x10000 build/IPhoneRemote.ino.bin
```

Scalony obraz `build/IPhoneRemote.ino.merged.bin` służy do pełnego wgrania od adresu 0 i **usuwa zapisane role i parowania**. Nie używaj go przy zwykłej aktualizacji. Kopia sprawdzonego firmware bazowego jest w `backups/verified-iphone-v1/`.

## Widoczność i USB

Stały losowy adres BLE: `C6:BD:A3:8E:96:5E`. Różni się od fabrycznego `10:BD:A3:8E:96:5E`, wcześniej zapamiętanego przez Maca pod starą nazwą „Krux Atax BT”. Nazwa, UUID HID, flagi i appearance mieszczą się w 28 bajtach głównego pakietu reklamowego; widoczność nazwy potwierdził niezależny skan CoreBluetooth.

Klient USB ustawia DTR/RTS true/true, co w tej konfiguracji nie resetuje płytki przy każdym otwarciu portu. Konsola używa ograniczonego czasowo odpytywania sprzętowego FIFO Serial/JTAG; nie należy równolegle włączać Arduino HWCDC ani innego sterownika USB.

## Testy

```sh
clang++ -std=c++17 tests/consumer_control_test.cpp -o build/consumer-control-test
build/consumer-control-test
clang++ -std=c++17 tests/routing_test.cpp -o build/routing-test
build/routing-test
.venv/bin/python tests/test_remote.py
.venv/bin/python tests/hardware_smoke.py
```

Opcjonalny test z Makiem jako drugim fizycznym centralem (nie jako Q8MAX):

```sh
clang -fobjc-arc -framework Foundation -framework CoreBluetooth tests/second_central.m -o build/second-central
.venv/bin/python tests/dual_connection.py
```

macOS może utrzymywać systemowe połączenie HID do czasu zakończenia procedury bezpieczeństwa także po callbacku odłączenia klienta CoreBluetooth. Test sprawdza stan płytki do 40 s po zamknięciu klienta, zamiast uznawać callback za natychmiastowe zwolnienie fizycznego połączenia.

## Źródła

- Oficjalne źródła Arduino-ESP32 4.0.0: lokalnie `hardware/espressif/esp32/libraries/BLE/`.
- ESP32-C6 BLE overview: https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-guides/ble/overview.html
- Indeks pakietów: https://espressif.github.io/arduino-esp32/package_esp32_index.json

## Czego nie ma w repozytorium

Celowo pominięte (`.gitignore`): klucz podpisujący aktualizacje (`keys/`), kopie zapasowe płytki (`backups/`), konfiguracja i zapisy testów z adresami Bluetooth (`device-config.json`, `*-test.json`) oraz pobierane narzędzia (`toolchain/`, `hardware/`, `downloads/`, `.venv/`). Po samym sklonowaniu testy na komputerze i emulator wymagają pakietów z `requirements.txt`, a kompilacja także Arduino-ESP32 4.0.0. Bez oryginalnego klucza `build.py` przerwie pracę: trzeba przywrócić `keys/update-signing-key.pem` z własnej kopii.

## Licencja

Projekt jest na licencji [MIT](LICENSE). Wyjątkiem jest biblioteka micro-ecc w `firmware/RadioModule/src/uECC/` (autor: Kenneth MacKay), która ma własną licencję [BSD 2-clause](firmware/RadioModule/src/uECC/LICENSE.txt).
