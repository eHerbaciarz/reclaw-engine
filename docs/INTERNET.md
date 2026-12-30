# Pokoje internetowe dla dwóch graczy

## Gospodarz w grze

Obaj gracze potrzebują tej samej wersji gry. Wybierz **Tryb wieloosobowy → Internet lub LAN**.

1. Wybierz **Bądź gospodarzem**, tryb i planszę. Gra otworzy port UDP 47811 i pokaże sześciocyfrowy kod oraz lokalny adres LAN. Gospodarz jest jednocześnie graczem. Nie trzeba uruchamiać Pythona ani przygotowywać pliku konfiguracyjnego.
2. W tej samej sieci znajomy wybiera **LAN - dołącz kodem** i wpisuje kod. Jeśli router blokuje wykrywanie, można podać adres LAN przez **Dołącz przez IPv4 i kod**.
3. Przez internet znajomy wybiera **Dołącz przez IPv4 i kod**. Podaj mu swój osiągalny publiczny IPv4 oraz kod. Adres oznaczony jako LAN zwykle działa tylko w domu. Cyfry i kropki wpisuje się klawiaturą albo wybiera padem. Po ostatniej części adresu wybierz **Połącz**. Wstecz usuwa znak.
4. Sprawdź adres dołączającego gracza i wybierz **Rozpocznij grę**. Gdy gospodarz zamknie grę, sesja się skończy.

Połączenie bezpośrednie wymaga dostępności UDP 47811 u gospodarza. Jeśli trzeba, zezwól grze na ruch przychodzący i przekieruj ten port na komputer gospodarza. Przy CGNAT bez publicznego IPv4 można użyć wspólnej sieci VPN z osiągalnymi adresami IPv4 lub serwera pośredniczącego. Kod służy do kojarzenia graczy, nie zapewnia szyfrowania. Wykrywanie LAN wysyła kod w sieci lokalnej. Używaj tej opcji w zaufanej sieci.

## Tryby

Każdy komputer prowadzi własną symulację poziomu. Widać pozycję drugiego gracza, ale przeciwnicy, skrzynie i przedmioty są osobne. Gospodarz rozstrzyga cele i wysyła wyniki. Opóźnienie może wpływać na moment kontaktu i trafienia.

| Tryb | Zasady pokoju |
|---|---|
| Wyścig | Wygrywa pierwszy na mecie. |
| Gorąca bomba | Przekaż bombę dotykiem. Po 30 s przegrywa jej posiadacz. |
| Berek | W ciągu 60 s zdobądź więcej czasu jako uciekający. Dotyk zamienia role. |
| Złota korona | Przejmij koronę dotykiem i utrzymaj ją łącznie przez 20 s. Po minucie liczy się przewaga. |
| Król wzgórza | Kontroluj strefę na La Roca przez 30 s. Limit rundy wynosi 90 s. |
| Polowanie na skarby | Zdobądź więcej punktów w 90 s na La Roca. |
| Wspólny łup | Zbierzcie łącznie 20 skarbów w 90 s. Ten sam przedmiot na obu kopiach planszy liczy się dwa razy. |
| Przetrwanie | Każdy zaczyna z dwoma dodatkowymi życiami. Pierwszy wyeliminowany przegrywa. |
| Kampania we dwoje | Każdy kończy swój poziom. Na etap przypadają trzy wspólne odrodzenia. |
| Boss Rush we dwoje | Każdy pokonuje własnego bossa i zbiera klejnot. Do kolejnej walki przechodzicie razem. |
| Pojedynek | Wygrywa pierwszy, kto trzy razy trafi przez ruchomą szczelinę. |
| Bitwa na pistolety | Pociski są przekazywane między planszami. Każdy ma dwa dodatkowe życia i odnawianą amunicję. |

## Opcjonalny serwer pośredniczący

Ten wariant pozwala dołączyć przez internet samym kodem po skonfigurowaniu tego samego serwera u obu graczy.

Na maszynie z publicznym adresem IPv4 i Pythonem 3.9 lub nowszym uruchom z katalogu projektu

```sh
python3 tools/race_relay.py --bind 0.0.0.0 --port 47812
```

W systemie Windows możesz użyć `py -3` zamiast `python3`. Serwer korzysta z biblioteki standardowej Pythona. Zezwól na ruch przychodzący UDP na porcie 47812 serwera. Jeśli serwer jest za routerem, przekieruj ten port na maszynę z serwerem. Gracze łączą się wychodząco. Proces musi działać przez całą rozgrywkę.

## Konfiguracja gry

Obaj gracze wpisują ten sam adres serwera w pierwszym wierszu pliku `race-relay.txt` w katalogu roboczym gry. Przykładowy format to `203.0.113.10:47812`. Podmień przykładowy adres na rzeczywisty IPv4. Domyślny port to 47812. Zmienna środowiskowa `RECLAW_RELAY` ma pierwszeństwo przed plikiem.

Do gry na jednym komputerze uruchom serwer bez argumentów i użyj adresu `127.0.0.1:47812` w obu instancjach gry. Bez argumentów serwer przyjmuje wyłącznie połączenia lokalne.

## Rozgrywka

1. W menu wieloosobowym wybierz **Internet lub LAN**.
2. Gospodarz wybiera **Serwer - utwórz pokój**, wybiera tryb i poziom, jeśli jest dostępny i przekazuje drugiemu graczowi sześć cyfr, razem z początkowymi zerami.
3. Drugi gracz wybiera **Serwer - dołącz kodem** i wpisuje cyfry z klawiatury albo wybiera je na liście padem. Wstecz usuwa ostatnią cyfrę.
4. Po dołączeniu rywala gospodarz wybiera **Rozpocznij grę**. Odliczanie zacznie się po załadowaniu planszy przez obie strony.

Wskaźnik „Serwer” pokazuje czas odpowiedzi serwera w milisekundach. Kod działa na jedną sesję. Po przerwaniu połączenia lub na rewanż utwórz nowy pokój.

## Ograniczenia prototypu

Serwer przekazuje pakiety UDP między dwiema sesjami. Nie przechowuje kont ani wyników. Kod umożliwia wejście do pokoju, a ruch nie jest szyfrowany. Do gry ze znajomymi udostępniaj kod prywatnie. Po zmianie adresu lub portu gracza w trakcie gry sesję trzeba utworzyć ponownie. Serwer usuwa nieaktywne pokoje po 15 sekundach oczekiwania lub po 90 sekundach bez ruchu podczas gry.
