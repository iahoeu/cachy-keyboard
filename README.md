# Iaho Keyboard Tool

## Co to dělá

Grafický editor rozložení klávesnice XKB pro CachyOS s KDE Plasma a Waylandem,
v portable verzi i pro Windows. Zobrazí rozložení ze systému, upraví výstupy
kláves, kombinace a role modifikátorů, vyzkouší mrtvé klávesy a Compose
a výsledek nastaví v KDE nebo nainstaluje do Windows. Rozhraní je česky
a anglicky.

Projekt se do verze 0.2.1 jmenoval Cachy Keyboard. Uložená rozložení, pravidla
Compose i nastavení zůstávají po přechodu zachované.

## Instalace na CachyOS

Stáhni balíček `iaho-keyboard-tool-VERZE-1-x86_64.pkg.tar.zst` ze stránky
[vydání na GitHubu](https://github.com/iahoeu/iaho-keyboard-tool/releases).
Nainstaluješ ho přes `pacman`, který použije systémové knihovny Qt, KDE a XKB.

```sh
sudo pacman -U ./iaho-keyboard-tool-VERZE-1-x86_64.pkg.tar.zst
```

Potom spusť **Iaho Keyboard Tool** z nabídky aplikací nebo příkazem
`iaho-keyboard-tool`. Balíček je sestavený pro x86_64 a aktuální CachyOS.
Vlastní sestavení balíčku spustíš příkazem `makepkg` v adresáři `packaging`
tohoto repozitáře. Pokud je checkout na svazku Windows, sestavuj na linuxovém
souborovém systému.

## Sestavení

Potřebuješ kompilátor C++20, CMake, pkg-config, Qt 6, libxkbcommon 1.9+
s libxkbregistry, data xkeyboard-config a KDE Frameworks 6 KConfig. Pro spuštění na Waylandu potřebuješ
plugin Qt Wayland.

## AppImage

Ve veřejném [vydání na GitHubu](https://github.com/iahoeu/iaho-keyboard-tool/releases)
je `IahoKeyboardTool-VERZE-x86_64.AppImage`, který používá systémové knihovny
(`qt6-base`, `qt6-wayland`, `kconfig`, `libxkbcommon`, `xkeyboard-config`,
`squashfuse`, `fuse2`). Potřebuje Qt 6.12+ a KConfig 6.33+, starší systém
nejdřív aktualizuj příkazem `sudo pacman -Syu`. Zkopíruj soubor do složky na linuxovém souborovém
systému, označ ho jako spustitelný a otevři.

```sh
chmod +x IahoKeyboardTool-VERZE-x86_64.AppImage
./IahoKeyboardTool-VERZE-x86_64.AppImage
```

Na Fedoře používá knihovna `squashfuse` FUSE 3, proto tam AppImage spusť
s `APPIMAGE_EXTRACT_AND_RUN=1`.

Vlastní sestavení varianty se systémovými knihovnami na x86_64 (vyžaduje
`squashfuse` a `fuse2`):

```sh
bash packaging/build-appimage.sh /cesta/k/appimagetool /tmp/iaho-keyboard-tool-appimage-build \
    --system-libraries \
    --update-info "gh-releases-zsync|iahoeu|iaho-keyboard-tool|latest|IahoKeyboardTool-*-x86_64.AppImage.zsync"
```

Volba `--update-info` vloží do AppImage metadata pro aktualizaci a vedle
balíčku vygeneruje odpovídající soubor `.zsync` pro AppImageLauncher /
AppImageUpdate.

Pro AppImage s přibalenými knihovnami Qt spusť
skript bez `--system-libraries`:

```sh
bash packaging/build-appimage.sh /cesta/k/appimagetool /tmp/iaho-keyboard-tool-appimage-build
```

## Sestavení ze zdrojů

```sh
cmake -S . -B /tmp/iaho-keyboard-tool-build
cmake --build /tmp/iaho-keyboard-tool-build
ctest --test-dir /tmp/iaho-keyboard-tool-build --output-on-failure
/tmp/iaho-keyboard-tool-build/iaho-keyboard-tool
```

Sestavuj na linuxovém souborovém systému, pokud se zdrojové soubory nacházejí
na připojeném svazku Windows, který neumožňuje nastavit bit spuštění.

## Použití

Vyber rozložení a klikni na klávesu. Do řádku úrovně pod klávesnicí napiš
znak nebo název symbolu XKB a potvrď ho klávesou Enter nebo přechodem jinam.
Prázdná hodnota znamená bez výstupu. Upravené klávesy mají barevnou tečku.
Tlačítko **↺** vrátí vybranou klávesu, **⋯ → Vrátit všechny změny** celé
rozložení. Vrstvu zobrazenou na klávesách přepínají tlačítka nad klávesnicí
nebo klik na Shift a AltGr. Caps Lock se přepíná klikem i stiskem a zůstane
zapnutý do dalšího stisku. Samotný Shift, AltGr nebo Caps Lock vybereš k úpravě
pravým tlačítkem myši. Když je editor aktivní, držené klávesy se zvýrazní a popisky se
přepočítají podle modifikátorů v právě otevřené mapě. Pro vyzkoušení mrtvé klávesy stiskni **▶** u její úrovně, pak vyber
další klávesu a stejným tlačítkem zkus její úroveň. **Soubor → Exportovat mapu
XKB** uloží kompletní mapu do souboru `.xkb`, **Exportovat pro Windows (.klc)**
vytvoří zdrojový soubor pro MSKLC.

Světlý nebo tmavý vzhled zvolíš v **⋯ → Motiv vzhledu**. Výchozí volba se řídí
systémem. Češtinu nebo angličtinu přepneš v **⋯ → Jazyk / Language**. Výchozí
jazyk je podle systému: čeština v českém prostředí, jinak angličtina. Kdo
přechází z Cachy Keyboard, zůstane u češtiny.

Když klávesa v editoru nereaguje na fyzický stisk, nemusí do systému nic
posílat. Typicky je to **Fn**, na některých klávesnicích umístěná tam, kde je
na nákresu Menu (například Keychron V3). Její funkci mění firmware klávesnice,
ne mapa XKB.

Tlačítkem **+ Kombinace** otevři vlastní kombinace, vyber modifikátory a zadej
výstup pro aktuální klávesu. Při výběru stejné kombinace znovu změníš její
výstup. Dialog používá skutečné modifikátory XKB. Běžné přiřazení AltGr je
`Mod5`, Alt je `Mod1` a Meta je `Mod4`. Klávesové zkratky zachycené
Plasmou nebo aplikací mohou mít při psaní přednost. Rozpracovanou
kombinaci odebereš tlačítkem **×** na jejím řádku. Kombinace z dříve
uloženého rozložení takto odebrat nelze.

**Role…** přepíše chování vybrané klávesy. Lze zvolit Shift,
Control, Alt, AltGr, Super, Caps Lock nebo Num Lock. Vlastní kombinace
a role lze použít v náhledu, exportovat nebo uložit jako součást
uživatelského rozložení načteného z katalogu.

Nahoře vedle výběru rozložení zvol **ISO** nebo **ANSI** a velikost
**plná** nebo **TKL**. ISO má vysoký Enter a kratší levý Shift s přídavnou
klávesou. ANSI má nízký Enter a klávesu BKSL nad ním. TKL zachovává
navigační klávesy a šipky, numerická část se zobrazí u plné velikosti.
Volba řídí pouze nákres a aplikace si ji pamatuje. České znaky se řídí
otevřenou mapou XKB, takže fungují i na nákresu ANSI.
[Tvary a velikosti klávesnic](https://www.keychron.com/blogs/news/qwerty-keyboard-layout)

Do pole **Zkouška rozložení** můžeš psát přímo. Výstup se počítá z právě
rozpracované mapy. Během rozepsané sekvence ji zrušíš klávesou Esc.

V dialogu **Pravidla Compose…** zadej jedno pravidlo na řádek
v syntaxi XCompose, například `<Multi_key> <c> <k> : "✓"`.
Na klávesu můžeš v editoru přiřadit symbol `Multi_key` a použít ji jako
Compose klávesu. **Vyzkoušet v editoru** pravidla použije jen v aktuálním
okně. **Uložit pro uživatele** po potvrzení upraví vlastní blok v uživatelském
souboru Compose. Použije se soubor z `XCOMPOSEFILE`, existující
`$XDG_CONFIG_HOME/XCompose` nebo `~/.XCompose`. Ostatní aplikace může být
potřeba spustit znovu a jejich podpora závisí na metodě vstupu.

Pro sdílení pravidel mezi Qt a GTK použij `~/.XCompose`. Qt 6 na Waylandu při
testu načetlo také `XCOMPOSEFILE` a `$XDG_CONFIG_HOME/XCompose`. Vstupní
metoda Simple v GTK 3 a 4 používá `~/.XCompose` nebo vlastní
`$XDG_CONFIG_HOME/gtk-3.0/Compose` a `$XDG_CONFIG_HOME/gtk-4.0/Compose`.
Soubor pro konkrétní verzi GTK má přednost před `~/.XCompose`.

V izolované relaci KWin bez externí vstupní metody prošly sekvence v Qt
6.12.1 a GTK 3.24.52 s výchozím nastavením. GTK 4.24.2 potřebovalo zvolit
metodu Simple pro danou aplikaci, například `GTK_IM_MODULE=simple název-aplikace`.
Ověření proběhlo ve standardních textových polích Qt a GTK. [GTK 3](https://docs.gtk.org/gtk3/class.IMContextSimple.html) · [GTK 4](https://docs.gtk.org/gtk4/class.IMContextSimple.html)

Volba **⋯ → Uložit nové rozložení** uloží ověřenou kopii do uživatelského
katalogu XKB, obvykle do `~/.config/xkb`.

**Nastavit v KDE…** přidá novou kopii na začátek seznamu KDE
a přepne na ni. Potvrď **Ponechat** do 15 sekund. Po stisknutí **Vrátit**
nebo vypršení času se obnoví předchozí nastavení Plasma. Uložená kopie
zůstává v katalogu XKB.

Okamžité přepnutí vyžaduje KDE Plasma 6.5 nebo novější. Pokud právě běžící
KWin ještě nemá uživatelský adresář XKB mezi svými cestami, editor nabídne
nastavení od příštího přihlášení. Pokud jsou volby XKB svázané s pořadím
rozložení, editor uloží novou kopii a pořadí lze nastavit ručně v KDE.

**⋯ → Nahradit vybrané rozložení v KDE** je dostupné u položek označených
**Aktivní** nebo **V KDE**. Uloží upravenou kopii a dosadí ji na stejnou
pozici v seznamu. Zachová pořadí ostatních rozložení i zkratku položky.
KDE na kopii přepne pro zkoušku s 15sekundovým potvrzením. Pokud jsi před
zkouškou používal jiné rozložení, po potvrzení se k němu vrátí. Původní
mapa zůstane v katalogu XKB.

**Soubor → Otevřít mapu XKB** načte dříve exportovaný soubor `.xkb`, pokud obsahuje
úplnou mapu s jedním rozložením. Načtenou mapu můžeš upravit, vyzkoušet
a znovu exportovat. Volby **Uložit nové rozložení** a **Nastavit v KDE**
z ní vytvoří samostatné rozložení, takže export slouží i jako
záloha pro přenos do nové instalace. Původní rozložení na cílovém systému být
nemusí. Multimediální klávesy a volby XKB určuje systém. Pokud se liší od
souboru, editor je po uložení vypíše. Pravidla Compose export neobsahuje,
zálohuj je zvlášť.

## Portable verze pro Windows

Ze stejných zdrojů lze sestavit i samostatně přenosnou (portable) verzi pro
Windows x86_64 bez instalátoru. Nastavení tvaru klávesnice se ukládá do
`iaho-keyboard-tool.ini` vedle `.exe`. Do systému a registru zapisuje jen
instalace rozložení do Windows.

- **Seznam rozložení** začíná rozloženími nastavenými ve Windows (aktivní je
  předvybrané), pokud k nim existuje protějšek v XKB. Vlastní rozložení
  (vlastní DLL, např. z MSKLC) editor načte přímo z tabulek DLL: znaky bez
  modifikátoru, se Shiftem, s AltGr a se Shift+AltGr včetně mrtvých kláves.
  Vlastní pravidla mrtvých kláves z DLL nepřebírá, skládání řídí Compose.
  Ostatní rozložení jsou seřazená podle názvu.
- **Přibalená data XKB a Compose:** aplikace při startu nastavuje
  `XKB_CONFIG_ROOT` a `XLOCALEDIR` na složky `share/X11/xkb` a
  `share/X11/locale` vedle `iaho-keyboard-tool.exe`.
- **Aktivovat ve Windows (portable):** spustí globální háček `WH_KEYBOARD_LL`
  s `SendInput`, takže upravené rozložení včetně `Mod5`/AltGr a pravidel
  Compose funguje v běžných aplikacích bez práv správce, dokud okno běží.
  Klávesu, kterou mapa XKB používá jako AltGr (`ISO_Level3_Shift`), háček
  Windows nepředá, takže aplikace nevidí Ctrl+Alt.
  *(Poznámka: v relaci přes Vzdálenou plochu / RDP nebo v oknech spuštěných
  jako správce může zachytávání kláves narážet na omezení.)*
- **Nainstalovat do Windows…:** vyrobí z upraveného rozložení DLL rozložení
  klávesnice (64bitovou do `System32` a 32bitovou pro WOW64 do `SysWOW64`),
  zapíše ho do `HKLM\SYSTEM\CurrentControlSet\Control\Keyboard Layouts`
  a přidá ho k jazyku v seznamu rozložení Windows. Požádá o práva správce
  (UAC). Správcovská část (`iaho-keyboard-tool.exe --layout-admin …`) zapíše jen
  DLL, jejichž kontrolní součty SHA-256 dostala na příkazovém řádku, a jen do
  rozložení, která sama nainstalovala. MSKLC není potřeba. Převezme se, co píšou klávesy hlavního bloku
  bez modifikátoru, se Shiftem, s AltGr (`Mod5`) a se Shift+AltGr, Caps Lock
  a mrtvé klávesy se skládáním podle Compose. Znaky mimo BMP a řetězce více
  znaků Windows rozložení bez ligatur neumí, tyto úrovně zůstanou prázdné.
  Rozložení nainstalované touto aplikací se v seznamu otevře z DLL. Po opravě
  klávesy stejné tlačítko nainstaluje novou verzi na jeho místo (soubor DLL
  má při každé instalaci nové jméno `cachy-<KLID>-<n>.dll`, protože Windows
  načtenou DLL nepřepíše). Programy, které rozložení už používají, uvidí
  změnu po přepnutí rozložení nebo po odhlášení.
- **Odinstalovat z Windows:** u rozložení nainstalovaného touto aplikací ho
  odebere ze seznamu, z registru i ze systémových složek. Soubor, který
  Windows ještě drží, se smaže při příštím restartu.
- **Exportovat pro Windows (.klc)…:** uloží rozložení do souboru `.klc`
  (UTF-16LE s BOM) pro Microsoft Keyboard Layout Creator (MSKLC). Sloupec
  AltGr odpovídá `Mod5`. Do Windows ho nainstaluješ přes MSKLC: *File → Load
  Source File*, *Project → Build DLL and Setup Package* a spuštění
  vytvořeného `setup.exe`.

Stáhni `IahoKeyboardTool-VERZE-win64-portable.zip` ze stránky
[vydání na GitHubu](https://github.com/iahoeu/iaho-keyboard-tool/releases),
rozbal ho do složky, kam smíš zapisovat, a spusť `iaho-keyboard-tool.exe`.

Sestavení portable složky v prostředí MSYS2 UCRT64 (vyžaduje `qt6-base`,
`libxkbcommon`, `xkeyboard-config`/`locale`, `cmake`, `ninja`, `gcc`):

```sh
bash packaging/build-win64-portable.sh /tmp/iaho-keyboard-tool-build /vystupni/adresar
```

## Licence

Vlastní kód Iaho Keyboard Tool je pod [licencí MIT](LICENSE). Systémové
knihovny se řídí vlastními licencemi.
Texty licencí knihoven přibalených k verzi pro Windows jsou ve složce `licenses`
vedle programu. Qt je pod LGPL 3.
