# Cachy Keyboard

## Co to dělá

Grafický editor místních rozložení XKB pro CachyOS s KDE Plasma a Waylandem.
První verze zobrazuje rozložení z katalogu XKB a z nastavení Plasmy, upravuje
existující úrovně kláves a umí vyzkoušet mrtvé klávesy. [Plán](docs/plan.md)
popisuje další kroky včetně aktivace rozložení v KDE a distribuce AppImage.

## Instalace na CachyOS

Stáhni balíček `cachy-keyboard-0.1.2-1-x86_64.pkg.tar.zst` ze stránky
[vydání na GitHubu](https://github.com/iahoeu/cachy-keyboard/releases).
Nainstaluješ ho přes `pacman`, který použije systémové knihovny Qt, KDE a XKB.

```sh
sudo pacman -U ./cachy-keyboard-0.1.2-1-x86_64.pkg.tar.zst
```

Potom spusť **Cachy Keyboard** z nabídky aplikací nebo příkazem
`cachy-keyboard`. Balíček je sestavený pro x86_64 a aktuální CachyOS.
Vlastní sestavení balíčku spustíš příkazem `makepkg` v adresáři `packaging`
tohoto repozitáře. Pokud je checkout na svazku Windows, sestavuj na linuxovém
souborovém systému.

## Sestavení

Potřebuješ kompilátor C++20, CMake, pkg-config, Qt 6, libxkbcommon 1.9+
s libxkbregistry, data xkeyboard-config a KDE Frameworks 6 KConfig. Pro spuštění na Waylandu potřebuješ
plugin Qt Wayland.

## AppImage

Ve veřejném [vydání na GitHubu](https://github.com/iahoeu/cachy-keyboard/releases)
je `CachyKeyboard-0.1.2-x86_64.AppImage`, který používá systémové knihovny
(`qt6-base`, `qt6-wayland`, `kconfig`, `libxkbcommon`, `xkeyboard-config`,
`squashfuse`, `fuse2`). Potřebuje Qt 6.12+ a KConfig 6.33+, starší systém
nejdřív aktualizuj příkazem `sudo pacman -Syu`. Zkopíruj soubor do složky na linuxovém souborovém
systému, označ ho jako spustitelný a otevři.

```sh
chmod +x CachyKeyboard-0.1.2-x86_64.AppImage
./CachyKeyboard-0.1.2-x86_64.AppImage
```

Na Fedoře používá knihovna `squashfuse` FUSE 3, proto tam AppImage spusť
s `APPIMAGE_EXTRACT_AND_RUN=1`.

Vlastní sestavení varianty se systémovými knihovnami na x86_64 (vyžaduje
`squashfuse` a `fuse2`):

```sh
bash packaging/build-appimage.sh /cesta/k/appimagetool /tmp/cachy-keyboard-appimage-build \
    --system-libraries \
    --update-info "gh-releases-zsync|iahoeu|cachy-keyboard|latest|CachyKeyboard-*-x86_64.AppImage.zsync"
```

Volba `--update-info` vloží do AppImage metadata pro aktualizaci a vedle
balíčku vygeneruje odpovídající soubor `.zsync` pro AppImageLauncher /
AppImageUpdate.

Pro vydání s přibalenými knihovnami Qt v soukromém repozitáři Gitea spusť
skript bez `--system-libraries`:

```sh
bash packaging/build-appimage.sh /cesta/k/appimagetool /tmp/cachy-keyboard-appimage-build
```

## Sestavení ze zdrojů

```sh
cmake -S . -B /tmp/cachy-keyboard-build
cmake --build /tmp/cachy-keyboard-build
ctest --test-dir /tmp/cachy-keyboard-build --output-on-failure
/tmp/cachy-keyboard-build/cachy-keyboard
```

Sestavuj na linuxovém souborovém systému, pokud se zdrojové soubory nacházejí
na připojeném svazku Windows, který neumožňuje nastavit bit spuštění.

## Použití

Vyber rozložení, klikni na klávesu a vyber úroveň v tabulce. Zadej znak nebo
název symbolu XKB a stiskni **Upravit úroveň**. Prázdná hodnota znamená bez
výstupu. Když je editor aktivní, držené klávesy se zvýrazní a popisky se
přepočítají podle modifikátorů v právě otevřené mapě. Pro vyzkoušení mrtvé klávesy stiskni **Vyzkoušet úroveň**, pak vyber
další klávesu a stejným tlačítkem zkus její úroveň. Tlačítko **Exportovat mapu
XKB** uloží kompletní mapu do souboru `.xkb`.

Pod tabulkou úrovní otevři **Vlastní kombinace**, vyber modifikátory a zadej
výstup pro aktuální klávesu. Při výběru stejné kombinace znovu změníš její
výstup. Dialog používá skutečné modifikátory XKB. Běžné přiřazení AltGr je
`Mod5`, Alt je `Mod1` a Meta je `Mod4`. Klávesové zkratky zachycené
Plasmou nebo aplikací mohou mít při psaní přednost.

**Role modifikátoru** přepíše chování vybrané klávesy. Lze zvolit Shift,
Control, Alt, AltGr, Super, Caps Lock nebo Num Lock. Vlastní kombinace
a role lze použít v náhledu, exportovat nebo uložit jako součást
uživatelského rozložení načteného z katalogu.

Nahoře v poli **Fyzická klávesnice** vyber **ISO** nebo **ANSI** a velikost
**plná** nebo **TKL**. ISO má vysoký Enter a kratší levý Shift s přídavnou
klávesou. ANSI má nízký Enter a klávesu BKSL nad ním. TKL zachovává
navigační klávesy a šipky, numerická část se zobrazí u plné velikosti.
Volba řídí pouze nákres a aplikace si ji pamatuje. České znaky se řídí
otevřenou mapou XKB, takže fungují i na nákresu ANSI.
[Tvary a velikosti klávesnic](https://www.keychron.com/blogs/news/qwerty-keyboard-layout)

Do pole **Zkouška rozložení** můžeš psát přímo. Výstup se počítá z právě
rozpracované mapy. Během rozepsané sekvence ji zrušíš klávesou Esc.

V dialogu **Vlastní pravidla Compose** zadej jedno pravidlo na řádek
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

Tlačítko **Uložit nové rozložení** uloží ověřenou kopii do uživatelského
katalogu XKB, obvykle do `~/.config/xkb`.

**Uložit a nastavit jako hlavní** přidá novou kopii na začátek seznamu KDE
a přepne na ni. Potvrď **Ponechat** do 15 sekund. Po stisknutí **Vrátit**
nebo vypršení času se obnoví předchozí nastavení Plasma. Uložená kopie
zůstává v katalogu XKB.

Okamžité přepnutí vyžaduje KDE Plasma 6.5 nebo novější. Pokud právě běžící
KWin ještě nemá uživatelský adresář XKB mezi svými cestami, editor nabídne
nastavení od příštího přihlášení. Pokud jsou volby XKB svázané s pořadím
rozložení, editor uloží novou kopii a pořadí lze nastavit ručně v KDE.

**Nahradit vybrané rozložení v KDE** je dostupné u položek označených
**Aktivní** nebo **V KDE**. Uloží upravenou kopii a dosadí ji na stejnou
pozici v seznamu. Zachová pořadí ostatních rozložení i zkratku položky.
KDE na kopii přepne pro zkoušku s 15sekundovým potvrzením. Pokud jsi před
zkouškou používal jiné rozložení, po potvrzení se k němu vrátí. Původní
mapa zůstane v katalogu XKB.

**Otevřít mapu XKB** načte dříve exportovaný soubor `.xkb`, pokud obsahuje
úplnou mapu s jedním rozložením. Načtenou mapu můžeš upravit, vyzkoušet
a znovu exportovat. Tlačítka **Uložit nové rozložení** a **Uložit a nastavit
jako hlavní** z ní vytvoří samostatné rozložení, takže export slouží i jako
záloha pro přenos do nové instalace. Původní rozložení na cílovém systému být
nemusí. Multimediální klávesy a volby XKB určuje systém. Pokud se liší od
souboru, editor je po uložení vypíše. Pravidla Compose export neobsahuje,
zálohuj je zvlášť.

## Licence

Vlastní kód Cachy Keyboard je pod [licencí MIT](LICENSE). Systémové
knihovny se řídí vlastními licencemi.
