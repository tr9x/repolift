# RepoLift

**RepoLift** to graficzny program dla **Arch Linuxa z KDE Plasma 6**, który wysyła foldery z Twojego komputera
na GitHuba: tworzy repozytorium, robi pierwszy commit, synchronizuje zmiany i publikuje wydania (releases).
Pliki trafiają na GitHuba **wyłącznie przez klucz SSH** – żadnych haseł i żadnego tokena w adresie `git remote`.

- Autor: **Z3r[0x30]**
- Wersja: **1.3.1**
- Technologia: C++20, Qt 6 (Widgets), CMake + Ninja
- Interfejs: polski (domyślnie) i angielski – przełączany w locie, bez restartu
- Licencja: **GNU GPLv3** (patrz plik `LICENSE`)

---

## 1. Co potrafi program

| Widok | Skrót | Do czego służy |
|---|---|---|
| **Nowy projekt** | `Ctrl+1` | Wybierasz folder i nazwę – RepoLift tworzy repozytorium na GitHubie, robi pierwszy commit i wysyła pliki. **README z Twojego projektu trafia na GitHuba bez zmian** (albo wskazujesz własny plik); `.gitignore` i `LICENSE` program dodaje tylko wtedy, gdy chcesz. |
| **Lokalny projekt** | `Ctrl+2` | Folder, który już jest repozytorium git: lista zmian, wybór plików do commita, opis commita, wysyłanie, pobieranie zmian, gałęzie, historia. |
| **Moje repozytoria** | `Ctrl+3` | Lista wszystkich Twoich repozytoriów z GitHuba: szukanie, klonowanie jednym kliknięciem, otwieranie w przeglądarce, publikowanie wydań. |
| **Klucze i Ustawienia** | `Ctrl+4` | Klucze SSH, token GitHub, tożsamość git (imię i e-mail), język, a także zakładka **O autorze / Wsparcie**. |

Dodatkowo:

- **Kontrola przed wysłaniem** (okno **Sprawdź przed wysłaniem**): ostrzeżenie dla plików **powyżej 50 MB**, blokada plików
  **od 100 MB** (GitHub ich nie przyjmie) z propozycją dopisania do `.gitignore` albo przeniesienia do **Git LFS**
  oraz wykrywanie **plików wrażliwych** (`.env`, `*.pem`, `*.key`, `id_rsa` i podobne).
- **Zrozumiałe komunikaty błędów** po polsku, z podpowiedzią i przyciskiem „napraw jednym kliknięciem”.
- **Konsola** (wysuwany panel u dołu okna, `Ctrl+L`): widać w niej każde polecenie `git` / `ssh` i odpowiedzi GitHuba.
  Token ani hasło klucza nigdy się tam nie pojawiają, bo program w ogóle nie podaje ich w poleceniach.
- Wygląd dopasowuje się sam do Twojego motywu KDE (jasny/ciemny Breeze, kolor akcentu) – także gdy zmienisz motyw
  podczas pracy programu.

---

## 2. Wymagania i instalacja zależności (Arch Linux)

Krok 1. Zainstaluj pakiety potrzebne do zbudowania i uruchomienia programu:

```bash
sudo pacman -S --needed qt6-base qt6-svg qt6-tools qtkeychain-qt6 cmake ninja git openssh
```

Krok 2. (Zalecane) Pakiety opcjonalne:

```bash
sudo pacman -S --needed kwallet ksshaskpass git-lfs
```

- `kwallet` – tu program zapisuje Twój token GitHub (zaszyfrowany, nigdy jako zwykły plik),
- `ksshaskpass` – okienko do wpisania hasła klucza SSH, jeśli zabezpieczysz klucz hasłem,
- `git-lfs` – potrzebny tylko wtedy, gdy chcesz wysyłać pliki większe niż 100 MB.

Krok 3. Do zbudowania **pakietu** (`makepkg`) potrzebna jest jeszcze grupa `base-devel`:

```bash
sudo pacman -S --needed base-devel
```

---

## 3. Struktura projektu

```
repolift/
├── CMakeLists.txt              # budowanie (wersja projektu jest tylko tutaj i w PKGBUILD)
├── PKGBUILD                    # lokalny pakiet Arch Linux (buduje z bieżącego folderu)
├── LICENSE                     # licencja GNU GPLv3 (pełny, oficjalny tekst)
├── README.md                   # ten plik
├── .gitignore
├── data/
│   └── repolift.desktop        # wpis w menu aplikacji KDE
├── resources/
│   ├── icons/
│   │   ├── repolift.svg        # ikona programu (skalowalna)
│   │   └── fallback/           # ikony SVG, używanych gdy motyw ikon ich nie ma
│   └── licenses/
│       ├── GPL-3.0.txt         # szablon licencji do wyboru w „Nowym projekcie”
│       └── Apache-2.0.txt
├── translations/
│   ├── app_pl.ts               # tłumaczenia polskie (kompilowane do .qm i wbudowane w program)
│   └── app_en.ts               # tłumaczenia angielskie
└── source/
    ├── main.cpp                # start programu, wiersz poleceń, wersja
    ├── core/                   # logika bez widoków
    │   ├── AppInfo.hpp         # nazwa, autor, IBAN/BIC, limity rozmiaru plików
    │   ├── AppContext.hpp      # wspólne usługi przekazywane widokom
    │   ├── Async.hpp           # uruchamianie pracy w tle (QtConcurrent)
    │   ├── ProcessRunner.*     # asynchroniczne QProcess (git, ssh, ssh-keygen)
    │   ├── GitService.*        # operacje git: init, commit, push, pull, gałęzie, LFS
    │   ├── GitTypes.hpp        # proste typy danych dla git
    │   ├── GitHubApi.*         # GitHub REST v3 (QNetworkAccessManager)
    │   ├── GitHubUrl.hpp       # rozpoznawanie adresów repozytoriów
    │   ├── SshManager.*        # wykrywanie kluczy, generator Ed25519, test `ssh -T`
    │   ├── AskpassHelper.hpp   # hasło klucza SSH bez zapisu na dysku
    │   ├── TokenStore.*        # token w KDE Wallet (qtkeychain)
    │   ├── FolderProbe.*       # rodzaj projektu i stan git folderu (w tle, tylko odczyt)
    │   ├── ProjectScanner.*    # skan folderu: rozmiary, pliki wrażliwe, typ projektu, README
    │   ├── ReadmeText.*        # README: szukanie w folderze, kontrola pliku, bezpieczne kopiowanie, opis z pierwszego akapitu
    │   ├── Templates.*         # README, .gitignore, LICENSE
    │   ├── Workflow.*          # kolejność kroków „Nowego projektu”
    │   ├── ErrorTranslator.*   # błędy git/ssh/GitHub → zrozumiały polski/angielski opis
    │   ├── FixExecutor.*       # przyciski „napraw jednym kliknięciem”
    │   ├── ActivityLog.*       # dane konsoli
    │   ├── Notifier.hpp        # komunikaty u góry okna i na pasku stanu
    │   ├── LanguageManager.*   # przełączanie PL/EN w locie
    │   ├── ThemeManager.*      # QSS budowany z aktualnej QPalette
    │   ├── Theme.hpp           # pomocnicze kolory motywu
    │   ├── IconProvider.*      # ikony z motywu KDE + zapasowe SVG, kolor dopasowany do motywu
    │   └── Settings.*          # QSettings (okno, ostatni projekt, język, …)
    └── ui/
        ├── MainWindow.*        # okno główne, pasek nawigacji, konsola, skróty
        ├── UiHelpers.*         # małe funkcje pomocnicze widoków
        ├── explorer/           # Eksplorator folderów (panel po lewej, tylko do odczytu)
        │   ├── ExplorerPanel.*      # miejsca, ścieżka, drzewo folderów, menu, historia
        │   ├── FolderTree.*         # drzewo: kliknięcia, wiersze projektów ze stanem git
        │   ├── PlaceList.*          # lista „Miejsca”
        │   ├── BreadcrumbBar.*      # klikalna ścieżka
        │   ├── LegendStrip.*        # objaśnienie kolorów i znaczków
        │   └── ExplorerStyle.*      # wspólny wygląd wierszy, znaczków i plakietek
        ├── pages/              # cztery widoki + model listy repozytoriów
        │   ├── NewProjectPage.*
        │   ├── LocalProjectPage.*
        │   ├── RepositoriesPage.*   (+ RepoModel.*)
        │   ├── SettingsPage.*
        │   └── PageBase.hpp
        ├── settings/           # zakładki widoku „Klucze i Ustawienia”
        │   ├── KeysTab.*            # klucze SSH
        │   ├── TokenTab.*           # token GitHub
        │   ├── IdentityTab.*        # imię i e-mail w git
        │   ├── LanguageTab.*        # język i wygląd
        │   └── AboutSupportWidget.* # O autorze / Wsparcie
        ├── dialogs/
        │   ├── PreflightDialog.*    # kontrola plików przed wysłaniem
        │   ├── ReleaseDialog.*      # publikowanie wydań
        │   └── AboutDialog.*
        └── widgets/            # własne kontrolki (przyciski kopiowania, układ zawijany, konsola, …)
```

Katalog z kodem nazywa się `source/`, a nie `src/`, bo `makepkg` sam tworzy katalog `./src` i dwa katalogi o tej
samej nazwie by się gryzły.

---

## 4. Test: budowanie i uruchomienie z folderu projektu

Krok 1. Wejdź do folderu projektu:

```bash
cd ~/repolift
```

Krok 2. Zbuduj program (wersja Release):

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

Krok 3. Uruchom:

```bash
./build/repolift
```

Program możesz też od razu otworzyć na wybranym folderze:

```bash
./build/repolift ~/Projects/moj-program
```

Jeśli w folderze jest już `.git`, otworzy się widok **Lokalny projekt**, w przeciwnym razie – **Nowy projekt**.
To samo działa z menu „Otwórz za pomocą” w menedżerze plików, gdy program jest zainstalowany jako pakiet.

> Uwaga: uruchomiony prosto z `build/` program nie ma jeszcze wpisu `.desktop`, więc Plasma na Waylandzie może
> pokazać ogólną ikonę w pasku zadań. Po instalacji pakietu (punkt 5) ikona jest prawidłowa.

---

## 5. Instalacja jako pakiet Arch Linux

Krok 1. W folderze projektu uruchom:

```bash
makepkg -si
```

`makepkg` zbuduje program z lokalnych plików (nie potrzebuje internetu ani zdalnego repozytorium), utworzy pakiet
`repolift-1.3.1-1-x86_64.pkg.tar.zst` i – dzięki `-i` – od razu go zainstaluje (poprosi o hasło `sudo`).

Krok 2. Znajdź **RepoLift** w menu aplikacji (kategoria Programowanie) albo uruchom w terminalu:

```bash
repolift
```

Pakiet instaluje:

| Plik | Miejsce |
|---|---|
| program | `/usr/bin/repolift` |
| wpis menu | `/usr/share/applications/repolift.desktop` |
| ikona | `/usr/share/icons/hicolor/scalable/apps/repolift.svg` |
| licencja programu (GNU GPLv3) | `/usr/share/licenses/repolift/LICENSE` |

### Usunięcie programu

```bash
sudo pacman -Rns repolift
```

To usuwa program i jego zależności zainstalowane tylko dla niego. Twoje ustawienia zostają w
`~/.config/Z3r0x30/repolift.conf` – możesz je skasować ręcznie. Token GitHub usuniesz w programie
(**Klucze i Ustawienia → Token GitHub → Usuń token**) albo w menedżerze KDE Wallet (wpis `RepoLift`).

---

## 6. Pierwsze uruchomienie – krok po kroku

### 6.1. Klucz SSH (przesyłanie plików)

1. Otwórz **Klucze i Ustawienia → Klucze SSH** (`Ctrl+4`).
2. Jeśli masz już klucz w `~/.ssh`, program go wykryje i pokaże na liście. Jeśli nie, w sekcji
   **Wygeneruj nowy klucz Ed25519** wpisz komentarz (np. `twoj@komputer`), opcjonalnie **hasło** i kliknij **Generuj klucz**.
3. Zaznacz klucz na liście i kliknij **Użyj tego klucza** (program będzie go stosował do każdej operacji git;
   pozycja **Wybór automatyczny** zostawia wybór samemu `ssh`). Potem kliknij **Kopiuj klucz publiczny** –
   klucz publiczny trafia do schowka, a przycisk na chwilę zmienia podpis na „Skopiowano!”.
4. Kliknij **Otwórz ustawienia kluczy na GitHubie**, wybierz **New SSH key**, wklej klucz i zapisz.
   (Zamiast kroków 3–4 możesz użyć **Dodaj do GitHuba** – ale wtedy token musi mieć uprawnienie `admin:public_key`.)
5. Kliknij **Sprawdź połączenie** – program wykona `ssh -T git@github.com`. Zielona plakietka
   „SSH: połączono jako …” w nagłówku okna (lewy górny róg, obok niej jest przycisk ponownego sprawdzenia)
   oznacza, że wszystko działa.
6. Jeśli klucz ma hasło, kliknij **Dodaj do ssh-agenta** – hasło wpisujesz raz, a program **nigdy nie zapisuje go
   na dysku ani nie podaje w poleceniu**.

### 6.2. Token GitHub (lista repozytoriów i tworzenie repozytoriów)

Token służy tylko do rozmowy z API GitHuba (tworzenie repozytorium, lista repozytoriów, wydania). Same pliki
idą przez SSH.

1. Otwórz **Klucze i Ustawienia → Token GitHub**.
2. Kliknij **Utwórz token klasyczny** – otworzy się GitHub z już zaznaczonymi uprawnieniami `repo` oraz
   `admin:public_key`. Wpisz nazwę, kliknij **Generate token** i skopiuj token.
   *Wariant szczegółowy:* **Utwórz token szczegółowy** → uprawnienia repozytorium: **Administration – Read and write**,
   **Contents – Read and write**, **Metadata – Read-only**.
3. Wklej token w polu **Osobisty token dostępu** i kliknij **Zweryfikuj token i pobierz profil**.
4. Gdy GitHub potwierdzi token, zobaczysz swoją nazwę użytkownika i awatar (także w lewym górnym rogu okna,
   w pasku nagłówka – kliknięcie otwiera ustawienia tokena).
   Token zostaje zapisany w **KDE Wallet** i będzie używany przy następnych uruchomieniach.

### 6.3. Tożsamość git

W **Klucze i Ustawienia → Tożsamość git** wpisz imię i adres e-mail, które git zapisze w commitach, albo kliknij
**Użyj moich danych z GitHuba** (wstawi Twoją nazwę i prywatny adres `…@users.noreply.github.com`, dzięki czemu
prawdziwy e-mail nie trafi do publicznych commitów). Kliknij **Zapisz**.

### 6.4. Język

**Klucze i Ustawienia → Język** albo przełącznik **PL / EN** w nagłówku okna. Cały interfejs zmienia się od razu.

---

## 7. Jak wysłać nowy projekt na GitHuba

1. Przejdź do **Nowy projekt** (`Ctrl+1`).
2. Wybierz folder w **Eksploratorze** (panel po lewej; kliknij folder dwa razy albo użyj menu prawego przycisku →
   **Wyślij na GitHuba jako nowy projekt**). Możesz też przeciągnąć folder na okno albo kliknąć **Wybierz folder…**
   (`Ctrl+O`). Wybrany folder widać na pasku u góry strony: nazwa, ścieżka, rodzaj projektu, liczba plików.
3. Wpisz **nazwę repozytorium** (litery, cyfry, `-`, `_`, `.`; bez spacji) i krótki opis (albo kliknij **Z README** –
   patrz punkt 7.1), wybierz **prywatne** lub **publiczne**.
4. W polu **README** zobacz, jaki plik pokaże strona repozytorium (patrz punkt 7.1) i zaznacz, czy program ma dodać
   `.gitignore` (dobrany do rodzaju projektu) oraz licencję.
5. Obejrzyj wynik kontroli plików (plakietka „Nie znaleziono problemów” albo lista ostrzeżeń).
6. Kliknij **Utwórz i wyślij na GitHub** (`Ctrl+Enter`). Postęp widzisz krok po kroku; szczegóły – w konsoli (`Ctrl+L`).

Jeżeli coś się nie powiedzie, program zatrzyma się na konkretnym kroku, wyjaśni przyczynę i pokaże przycisk
naprawy. Po poprawce wystarczy kliknąć **Spróbuj ponownie** – istniejące już repozytorium zostanie ponownie użyte,
a nie utworzone drugi raz.

### 7.1. README i opis repozytorium

Strona repozytorium na GitHubie pokazuje pod listą plików zawartość pliku **README**. W polu **README** (karta
**Pliki do utworzenia**) widzisz, skąd on będzie pochodził:

| Wybór | Kiedy się pojawia | Co się dzieje |
|---|---|---|
| **Plik projektu: README.md** | W folderze projektu jest już README (`README.md`, `readme.md`, `README.rst`, `README.txt` … – wielkość liter nie ma znaczenia). | README jest wysyłany na GitHuba **dokładnie taki, jaki jest**. RepoLift nie dodaje własnego i niczego w Twoim pliku nie zmienia. Nie ma tu nic do wyboru, bo Twój plik zawsze wygrywa. |
| **Mój plik: …** | Folder nie ma README, a Ty klikniesz **Wybierz plik…** (`Ctrl+Shift+R`) i wskażesz plik z dowolnego miejsca (np. `OPIS.md`). | Plik jest **kopiowany** do projektu pod nazwą, jakiej szuka GitHub (`README.md`, `README.rst`, `README.adoc`, `README.txt` …) i trafia do pierwszego commita. Oryginał zostaje na swoim miejscu. Program nigdy nie nadpisuje istniejącego pliku. |
| **Prosty README z programu** | Folder nie ma README i nie wskazałeś pliku. | RepoLift zapisuje krótki `README.md` (nazwa, opis, licencja). |
| **Bez README** | Wybierasz to z listy. | Żaden README nie jest dodawany. |

Program sprawdza README, zanim cokolwiek wyśle:

- plik musi istnieć, dać się odczytać i nie być pusty,
- musi być **tekstowy i zapisany w UTF-8** (inaczej polskie litery wyglądałyby na GitHubie źle – zapisz go w UTF-8),
- GitHub pokazuje tylko początek pliku **większego niż 500 KB** – program ostrzega.

Jeśli **własny** plik nie spełnia tych warunków, przycisk **Utwórz i wyślij na GitHub** jest wyłączony, a pod listą widać
czerwony komunikat z powodem (wybierz inny plik). Przy README z folderu projektu dostajesz tylko pomarańczowe ostrzeżenie.

**Opis repozytorium z README.** Krótki opis, który GitHub pokazuje obok nazwy repozytorium (do 350 znaków), program
bierze z README: pomija tytuł, plakietki, spis treści, bloki kodu, tabele i instrukcję instalacji i wstawia **pierwszy
akapit opisu**. Dzieje się to samo po wybraniu folderu albo pliku – ale tylko wtedy, gdy pole **Opis** jest puste albo
zawiera wcześniejszy tekst z README. To, co wpiszesz ręcznie, nigdy nie jest nadpisywane. Przycisk **Z README** wstawia
opis ponownie (np. po zmianie pliku); **Ctrl+Z** w polu przywraca poprzedni tekst. Po wybraniu innego folderu pole
**Opis** zaczyna się od nowa – tak samo jak nazwa.

### Kontrola przed wysłaniem (pre-flight)

| Sytuacja | Co robi program |
|---|---|
| Plik **> 50 MB** | Ostrzega i pyta, co zrobić. |
| Plik **≥ 100 MB** | Blokuje wysyłkę (limit GitHuba). Możesz **Wykluczyć (.gitignore)** albo **Śledzić przez Git LFS**. |
| Plik wrażliwy (`.env`, `*.pem`, `*.key`, `id_rsa`, …) | Pokazuje go na liście i proponuje **Wyklucz wszystkie oznaczone pliki**. |

---

## 8. Praca z lokalnym projektem

1. **Lokalny projekt** (`Ctrl+2`) → kliknij projekt w **Eksploratorze** (foldery z repozytorium git mają kolorowy
   znaczek stanu) albo wybierz folder z `.git` (`Ctrl+O`).
2. Zaznacz pliki, które mają trafić do commita, i wpisz **Opis commita** (pierwszy wiersz = podsumowanie).
3. **Zatwierdź i wyślij na GitHub** (`Ctrl+Enter`) albo **Tylko zatwierdź** (`Ctrl+Shift+Enter`).
4. **Pobierz zmiany** ściąga nowości z GitHuba; **Nowa gałąź…** tworzy gałąź; plakietka obok pokazuje stan
   synchronizacji („Wszystko aktualne”, „Do wysłania: N”, „Do pobrania: N”).
5. Jeśli zdalny adres („origin”) to HTTPS, program ostrzeże, że wysyłanie nie działałoby na kluczu SSH, i da
   przycisk **Przełącz na SSH**.

### 8.1. Eksplorator folderów

Panel po lewej pokazuje Twoje foldery, żebyś nie musiał niczego przenosić ani szukać w menedżerze plików.
**Eksplorator tylko czyta** – nie kopiuje, nie przenosi i nie usuwa plików.

- **Miejsca**: folder domowy, folder projektów (z gwiazdką; program sam wykrywa `Projekty`, `Projects`, `Dev`, `Code`,
  `src`, `git`, `repos`; zmienisz go w menu → **Ustaw jako folder projektów**), Dokumenty, Pobrane, dyski w
  `/run/media`, `/media`, `/mnt` oraz własne miejsca (przycisk **+**).
- **Foldery**: drzewo z klikalną ścieżką u góry (`F6` albo kliknięcie w puste miejsce – wpisujesz ścieżkę, np. `~/Projekty`).
  Przyciski **Wstecz / Dalej / Wyżej** (`Alt+←`, `Alt+→`, `Alt+↑`).
- Folder z projektem ma pod nazwą rodzaj i gałąź („C++ · main”) oraz plakietki stanu: *zmiany*, *↑ do wysłania*,
  *↓ do pobrania*, *aktualne*, *tylko lokalnie*, *bez Gita*. Znaczek na ikonie ma kształt i kolor
  (kropka – zmiany, strzałka – wysyłanie/pobieranie, ptaszek – aktualne, szare koło – tylko lokalnie, puste koło – bez Gita).
- Kliknięcie **projektu** otwiera go (z `.git` – w „Lokalnym projekcie”). Zwykły folder rozwija się po kliknięciu, a
  dwa kliknięcia (albo `Enter`) otwierają go jako nowy projekt do wysłania. Podczas trwającej operacji przeglądanie
  działa, ale otwarcie innego projektu jest wstrzymane.
- `Ctrl+B` pokazuje / ukrywa panel. Przy oknie węższym niż ok. 1060 px oraz w „Kluczach i Ustawieniach” panel jest
  schowany (`Ctrl+B` pokazuje go na chwilę). Poniżej ok. 1280 px pasek nawigacji zwęża się do samych ikon.
  Szerokość panelu przeciągasz myszą – program ją pamięta.
- Menu prawego przycisku: otwórz, pokaż w menedżerze plików, kopiuj ścieżkę (`Ctrl+Shift+C`), dodaj do miejsc,
  otwórz terminal tutaj, ustaw jako folder projektów, odśwież stan Gita (`F5`). Stan projektów odświeża się też po commicie / wysyłce oraz
  po powrocie do okna programu.

### 8.2. Paleta poleceń (`Ctrl+K`)

Naciśnij `Ctrl+K`, wpisz kilka liter i `Enter` – bez myszy. Znajdziesz tu strony programu, akcje (Eksplorator,
wybór folderu, konsola, odświeżanie, zmiana języka, O programie) oraz **ostatnie projekty** (do 10, najnowszy pierwszy).
Wyszukiwanie wybacza: „nk” znajdzie „notatnik-qt”; kilka słów oznacza, że każde musi pasować. Strzałki wybierają,
`Esc` zamyka.

## 9. Moje repozytoria

- **Szukaj** (`Ctrl+F`) działa po nazwie, opisie i języku.
- **Sklonuj repozytorium** zapisuje kopię w folderze `~/Projects` (domyślnie; zmienisz go przyciskiem
  **Zmień folder…** albo **Użyj folderu z Eksploratora**). Gdy repozytorium jest już na dysku, przycisk zmienia się w **Otwórz w Lokalnym projekcie**.
- **Otwórz na GitHubie** otwiera stronę repozytorium w przeglądarce.
- **Opublikuj wydanie…** tworzy wydanie (tag, tytuł, opis – także generowany automatycznie przez GitHuba; można je
  oznaczyć jako wersję wstępną albo zapisać jako szkic) i opcjonalnie dołącza wskazane pliki (binaria, archiwa).
- **Odśwież** (`F5`) pobiera listę od nowa. Przy wejściu do widoku lista odświeża się sama, jeśli ostatnie
  pobranie było dawniej niż 30 sekund temu.

---

## 10. Skróty klawiszowe

| Skrót | Działanie |
|---|---|
| `Ctrl+1` … `Ctrl+4` | Przełączenie widoku |
| `Ctrl+K` | Paleta poleceń: strony, akcje i ostatnie projekty |
| `Ctrl+B` | Pokaż / ukryj Eksplorator |
| `F6` | Wpisz ścieżkę w Eksploratorze |
| `Alt+←` / `Alt+→` / `Alt+↑` | Eksplorator: wstecz / dalej / folder nadrzędny |
| `Ctrl+L` | Pokaż / ukryj konsolę |
| `F5` | Odśwież |
| `Ctrl+F` | Szukaj repozytorium |
| `Ctrl+O` | Wybierz folder (Nowy / Lokalny projekt) |
| `Ctrl+Shift+R` | Wybierz własny plik README (Nowy projekt) |
| `Ctrl+Enter` | Utwórz i wyślij / Zatwierdź i wyślij |
| `Ctrl+Shift+Enter` | Tylko zatwierdź (Lokalny projekt) |
| `F1` | O programie / Wsparcie |
| `Ctrl+Q` | Zakończ |

## 11. Wiersz poleceń

```text
repolift [folder]     otwiera program na podanym folderze
repolift --version    wypisuje wersję
repolift --help       pomoc
```

## 12. Gdzie program trzyma dane

| Co | Gdzie |
|---|---|
| Ustawienia (okno, język, Eksplorator: położenie, miejsca, szerokość) | `~/.config/Z3r0x30/repolift.conf` |
| Token GitHub | KDE Wallet, wpis `RepoLift` |
| Klucze SSH | `~/.ssh/` (program tylko je czyta i, na Twoje życzenie, tworzy nowe) |
| Hasło klucza SSH | nigdzie nie jest zapisywane – trafia tylko do `ssh-keygen` / `ssh-add` na czas jednego polecenia (przez środowisko procesu potomnego, nie przez wiersz poleceń) |

---

## 13. Rozwiązywanie problemów

| Objaw | Co zrobić |
|---|---|
| CMake: `Could NOT find Qt6Keychain` | `sudo pacman -S qtkeychain-qt6` |
| CMake: brak `Qt6LinguistTools` | `sudo pacman -S qt6-tools` |
| `makepkg`: brak `fakeroot` / `gcc` | `sudo pacman -S --needed base-devel` |
| Plakietka „SSH: brak dostępu” | Dodaj klucz publiczny na GitHubie (punkt 6.1) i kliknij **Sprawdź połączenie**. Ręcznie: `ssh -T git@github.com`. |
| „SSH: nie zainstalowano” | `sudo pacman -S openssh` |
| Program pyta o hasło klucza przy każdej operacji | Kliknij **Dodaj do ssh-agenta** albo zainstaluj `ksshaskpass`. |
| „Nie można odczytać KDE Wallet” | Zainstaluj `kwallet`, uruchom usługę portfela (menedżer KDE Wallet) i wpisz token ponownie. |
| Plik > 100 MB | Wyklucz go albo zainstaluj `git-lfs` (`sudo pacman -S git-lfs`) i wybierz **Śledź przez Git LFS**. |
| „Token ma za mało uprawnień” | Utwórz token z uprawnieniami z punktu 6.2 i wklej go ponownie. |
| Ikona w pasku zadań jest ogólna | Zainstaluj pakiet (`makepkg -si`) – ikona jest powiązana z plikiem `.desktop`. |
| Przycisk **Utwórz i wyślij** jest szary, a pod polem **README** jest czerwony komunikat | Wybrany własny plik nie nadaje się na README (np. nie jest w UTF-8 albo jest pusty). Zapisz go poprawnie albo kliknij **Wybierz plik…** i wskaż inny. |
| Na GitHubie widać README z programu, a nie mój | W polu **README** wybierz **Mój plik** (jeśli folder nie ma README). README leżący w folderze projektu jest zawsze wysyłany bez zmian. |

---

## 14. Wersjonowanie (jak podnieść numer wersji)

Numer wersji jest zapisany w dwóch miejscach, a program pokazuje go sam (tytuł okna, pasek stanu, zakładka
**O autorze / Wsparcie**, opcja `--version`):

1. `CMakeLists.txt` → `project(RepoLift VERSION X.Y.Z …)`
2. `PKGBUILD` → `pkgver=X.Y.Z`

Zmień oba numery na ten sam, a następnie zbuduj ponownie.

## 15. Licencja, autor i wsparcie

Copyright © 2026 Z3r[0x30]. Program jest wolnym oprogramowaniem udostępnianym na licencji
**GNU General Public License, wersja 3 (GNU GPLv3)** – pełny tekst jest w pliku `LICENSE` oraz na stronie
<https://www.gnu.org/licenses/gpl-3.0.html>. Każdy plik źródłowy ma znacznik `SPDX-License-Identifier: GPL-3.0-only`.
Program jest udostępniany **bez jakiejkolwiek gwarancji**.
Autor: **Z3r[0x30]**.

Jeśli RepoLift jest dla Ciebie przydatny i chcesz wesprzeć jego dalszy rozwój, możesz zrobić dobrowolny przelew
bankowy (w programie: **Klucze i Ustawienia → O autorze / Wsparcie** – każdy numer ma przycisk **Kopiuj**):

- **IBAN:** `PL 15 1050 1243 1000 0090 6374 2739`
- **BIC / SWIFT:** `INGBPLPW`

Dziękuję!

---

## 16. Historia wersji

| Wersja | Zmiany |
|---|---|
| **1.3.1** | Poprawki po przeglądzie kodu: wyszukiwanie w palecie ignoruje polskie znaki („lodz” znajdzie „Łódź”), wyższa lista wyników, menu „Ostatnie” pokazuje ścieżki i pomija usunięte foldery, przycisk klonowania sprawdza zapis w folderze, mniej odczytów dysku w głównym wątku Eksploratora. |
| **1.3.0** | Przycisk **Ostatnie** w pasku okna (lista ostatnich projektów, wyczyszczenie listy). W menu folderu w Eksploratorze: **Otwórz terminal tutaj** (Konsole, gdy jest zainstalowana). |
| **1.2.0** | Paleta poleceń `Ctrl+K` (strony, akcje, ostatnie projekty, wyszukiwanie z literówkami). Przycisk **Użyj folderu z Eksploratora** przy klonowaniu repozytorium. |
| **1.1.0** | **Eksplorator folderów i nowa nawigacja.** Panel po lewej (tylko do odczytu) z miejscami, klikalną ścieżką, drzewem folderów i stanem git każdego projektu (zmiany, do wysłania, do pobrania, tylko lokalnie) – nie trzeba już przenosić folderów. Pasek projektu zastępuje ramkę przeciągania i listę ostatnich projektów. Zwężany pasek nawigacji, `Ctrl+B`, zapamiętywana szerokość panelu, większe okno startowe. Pytanie o potwierdzenie przy zmianie projektu z niezapisanym opisem. |
| **1.0.2** | **README z projektu na GitHubie.** Pole wyboru README w „Nowym projekcie”: Twój README z folderu jest wysyłany bez zmian (także `readme.md` małymi literami – wcześniej program dopisywał wtedy własny `README.md`), własny plik z dowolnego miejsca, prosty README z programu albo żaden. Opis repozytorium wstawiany z README (przycisk **Z README**). Kontrola pliku README (UTF-8, rozmiar, pusty). Naprawiony błąd, który zamykał program przy drugiej wysyłce w tej samej sesji. Opis zaczyna się od nowa po zmianie folderu. |
| 1.0.1 | Zakładka „O autorze / Wsparcie” pokazuje tylko pseudonim **Z3r[0x30]**; licencja programu to GNU GPLv3. |
| 1.0.0 | Pierwsze wydanie. |
