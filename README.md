# Cachy Keyboard

## Co to dělá

Grafický editor místních rozložení XKB pro CachyOS s KDE Plasma a Waylandem.
První verze zobrazuje rozložení z katalogu XKB a z nastavení Plasmy, upravuje
existující úrovně kláves a umí vyzkoušet mrtvé klávesy. [Plán](docs/plan.md)
popisuje další kroky včetně aktivace rozložení v KDE a distribuce AppImage.

## Sestavení

Potřebuješ kompilátor C++20, CMake, pkg-config, Qt 6, libxkbcommon 1.9+
s libxkbregistry a data xkeyboard-config. Pro spuštění na Waylandu potřebuješ
plugin Qt Wayland.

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
výstupu. Pro vyzkoušení mrtvé klávesy stiskni **Vyzkoušet úroveň**, pak vyber
další klávesu a stejným tlačítkem zkus její úroveň. Tlačítko **Exportovat mapu
XKB** uloží kompletní mapu do souboru `.xkb`.

Aktivace v KDE, přímé nahrazení a otevření exportované mapy v editoru jsou
naplánované v dalších milnících.
