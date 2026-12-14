# Hamster Linux - paleta 16 kolorow konsoli VGA (kolejnosc ANSI: 0 czarny, 1 czerwony,
# 2 zielony, 3 brazowy, 4 niebieski, 5 fioletowy, 6 turkusowy, 7 jasnoszary, 8-15 jasne).
#
# twin rysuje menu i okna stalymi kolorami, wiec "kolory interfejsu" to podmiana
# wybranych pozycji palety:
#   2 (zielony)    - zaznaczenie w menu, przyciski
#   7 (jasnoszary) - tlo menu i paska (takze zwykly tekst w terminalach)
#   1 (czerwony)   - litery skrotow w menu
#   4 (niebieski)  - ramki okien (takze niebieskie tlo pulpitu)
#   15 (bialy)     - tytuly okien (takze pogrubiony bialy tekst)
#   6 (turkusowy)  - przyciski na ramce okna (takze turkusowy tekst)

pal_base() {
    case "$1" in
        soft)     echo "1d1f21 cc6666 8fb26b d8a35d 5f81b3 a87cbf 5fa8ad c5c8c6 4b4e52 e08a8a b5d68f f0c674 81a2be c6a0d6 8abeb7 eaeaea" ;;
        gray)     echo "000000 4b4b4b 767676 777777 2f2f2f 5c5c5c 878787 b4b4b4 696969 969696 c1c1c1 ededed 7a7a7a a7a7a7 d2d2d2 ffffff" ;;
        green)    echo "000000 174b20 257633 257733 0e2f14 1c5c27 2a873a 38b44d 21692d 2f9640 3cc153 4aed66 267a34 34a748 41d25a 50ff6e" ;;
        amber)    echo "000000 4b3300 765100 775200 2f2000 5c3f00 875d00 b47c00 694800 966700 c18500 eda400 7a5400 a77300 d29100 ffb000" ;;
        contrast) echo "000000 ff0000 00ff00 ffaa00 0000ff ff00ff 00ffff c0c0c0 707070 ff6060 60ff60 ffff00 6060ff ff60ff 60ffff ffffff" ;;
        *)        echo "000000 aa0000 00aa00 aa5500 0000aa aa00aa 00aaaa aaaaaa 555555 ff5555 55ff55 ffff55 5555ff ff55ff 55ffff ffffff" ;;
    esac
}

# pal_apply TTY BAZA "indeks=rrggbb indeks=rrggbb ..."
pal_apply() {
    _tty="$1"; _base="$2"; _ovr="$3"
    if { [ "$_base" = vga ] || [ -z "$_base" ]; } && [ -z "$_ovr" ]; then
        printf '\033]R' > "$_tty" 2>/dev/null
        return
    fi
    _i=0; _out=""
    for _c in $(pal_base "$_base"); do
        for _o in $_ovr; do
            [ "${_o%%=*}" = "$_i" ] && _c="${_o#*=}"
        done
        _out="$_out$(printf '\033]P%X%s' "$_i" "$_c")"
        _i=$((_i + 1))
    done
    printf '%s' "$_out" > "$_tty" 2>/dev/null
}

# Gotowe kolory do wyboru: "rrggbb Nazwa"
pal_choices() {
    case "$1" in
        select) printf '%s\n' "00aa00 Green (standard)" "2058c8 Blue" "008888 Teal" "7a3cc8 Purple" "c02828 Red" "d07000 Orange" "a0a000 Olive" "707070 Gray" ;;
        menu)   printf '%s\n' "aaaaaa Light gray (standard)" "c8c8c8 Silver" "dcd0a8 Beige" "a8c0dc Light blue" "b4d4a8 Light green" "dcb4c4 Pink" "c8b4dc Lavender" ;;
        keys)   printf '%s\n' "aa0000 Red (standard)" "0000aa Dark blue" "007800 Dark green" "9a009a Magenta" "8a5000 Brown" "000000 Black" ;;
        frame)  printf '%s\n' "0000aa Blue (standard)" "3c3c3c Dark gray" "006464 Dark teal" "50007a Purple" "780000 Dark red" "005000 Dark green" "000000 Black" ;;
        title)  printf '%s\n' "ffffff White (standard)" "ffff55 Yellow" "55ffff Light cyan" "55ff55 Light green" "ffb000 Amber" "ff9090 Light red" ;;
        gadget) printf '%s\n' "00aaaa Cyan (standard)" "2080d0 Sky blue" "aa5500 Brown" "6060a0 Slate" "00a060 Sea green" "a04080 Plum" ;;
        login)  printf '%s\n' "0000aa Blue" "000000 Black" "3c3c3c Dark gray" "006464 Dark teal" "50007a Purple" "780000 Dark red" "005000 Dark green" "805000 Brown" ;;
        light)  printf '%s\n' "ffff55 Yellow" "ffffff White" "aaaaaa Light gray" "55ffff Light cyan" "55ff55 Light green" "ff55ff Pink" "ff5555 Light red" "ffb000 Amber" ;;
    esac
}
