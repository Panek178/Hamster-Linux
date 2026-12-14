# Hamster Linux - prosta biblioteka interfejsu tekstowego dla okien twina.
# Obsluga klawiatury (strzalki, Enter, Esc, Spacja) i myszy (raporty xterm,
# ktore twterm przekazuje programom: klikniecie, kolko).
#
# Uzycie:  . /usr/local/lib/hamster/ui.sh ; ui_init ; ... ; ui_end

UI_ESC=$(printf '\033')
UI_CR=$(printf '\r')
UI_NL=$(printf '\nx'); UI_NL=${UI_NL%x}
UI_TAB=$(printf '\t')

# kolory (twterm/linux): tytul, zaznaczenie (zielony = "Selection color" z Personalize), tekst
UI_C_TITLE="$(printf '\033[0;1;37;44m')"
UI_C_SEL="$(printf '\033[0;30;42m')"
UI_C_TEXT="$(printf '\033[0;37;40m')"
UI_C_DIM="$(printf '\033[0;1;30;40m')"
UI_C_HINT="$(printf '\033[0;33;40m')"
UI_C_OFF="$(printf '\033[0m')"

HAMSTER_DIR="$HOME/.hamster"
[ -n "$HOME" ] && [ "$HOME" != / ] && mkdir -p "$HAMSTER_DIR" 2>/dev/null

ui_size() {
    set -- $(stty size </dev/tty 2>/dev/null)
    UI_ROWS=${1:-24}; UI_COLS=${2:-80}
    [ "$UI_ROWS" -gt 2 ] 2>/dev/null || UI_ROWS=24
    [ "$UI_COLS" -gt 10 ] 2>/dev/null || UI_COLS=80
}

ui_init() {  # [wiersze kolumny] - oczekiwany rozmiar okna ustawiany przez twin
    # twin zmienia rozmiar nowego okna chwile po jego otwarciu (Resize w .twinrc);
    # poczekaj na docelowy rozmiar (max ~4 s), zeby nie rysowac dla starego
    if [ -n "$1" ] && [ -z "$HAMSTER_EMBEDDED" ]; then
        _i=0
        while [ "$_i" -lt 16 ]; do
            [ "$(stty size </dev/tty 2>/dev/null)" = "$1 $2" ] && break
            usleep 250000; _i=$((_i + 1))
        done
    fi
    UI_STTY=$(stty -g </dev/tty 2>/dev/null)
    stty -icanon -echo min 1 time 0 </dev/tty 2>/dev/null
    # raporty myszy (klikniecia) + ukryty kursor
    printf '\033[?1000h\033[?25l'
    trap 'ui_end; exit 130' INT TERM HUP
    ui_size
}

ui_end() {
    printf '\033[?1000l\033[?25h\033[0m'
    if [ -n "$UI_STTY" ]; then stty "$UI_STTY" </dev/tty 2>/dev/null; else stty sane </dev/tty 2>/dev/null; fi
}

# tymczasowy powrot do trybu "normalnego" (np. pytanie o nazwe)
ui_cooked() { printf '\033[?1000l\033[?25h'; stty sane </dev/tty 2>/dev/null; }
ui_raw()    { stty -icanon -echo min 1 time 0 </dev/tty 2>/dev/null; printf '\033[?1000h\033[?25l'; }

ui_getc() {
    UI_C=$(dd bs=1 count=1 </dev/tty 2>/dev/null; echo x)
    UI_C=${UI_C%x}
}

ui_ord() { printf '%d' "'$1"; }

# Czeka na zdarzenie. Ustawia UI_KEY:
#   UP DOWN LEFT RIGHT PGUP PGDN HOME END ENTER ESC SPACE TAB BKSP
#   CHAR (znak w UI_CH), MOUSE (UI_MB: 0 lewy, 1 srodkowy, 2 prawy, 4/5 kolko; UI_MX/UI_MY od 1)
ui_key() {
    _empty=0
    while true; do
        ui_getc
        case "$UI_C" in
            "$UI_NL"|"$UI_CR") UI_KEY=ENTER; return ;;
            " ") UI_KEY=SPACE; return ;;
            "$UI_TAB") UI_KEY=TAB; return ;;
            "$(printf '\177')"|"$(printf '\010')") UI_KEY=BKSP; return ;;
            "$UI_ESC")
                stty min 0 time 2 </dev/tty 2>/dev/null
                ui_getc
                if [ -z "$UI_C" ]; then stty min 1 time 0 </dev/tty 2>/dev/null; UI_KEY=ESC; return; fi
                if [ "$UI_C" != "[" ] && [ "$UI_C" != "O" ]; then stty min 1 time 0 </dev/tty 2>/dev/null; UI_KEY=ESC; return; fi
                ui_getc; S="$UI_C"
                case "$S" in
                    A) UI_KEY=UP ;; B) UI_KEY=DOWN ;; C) UI_KEY=RIGHT ;; D) UI_KEY=LEFT ;;
                    H) UI_KEY=HOME ;; F) UI_KEY=END ;;
                    M)
                        stty min 1 time 0 </dev/tty 2>/dev/null
                        ui_getc; b=$(ui_ord "$UI_C")
                        ui_getc; x=$(ui_ord "$UI_C")
                        ui_getc; y=$(ui_ord "$UI_C")
                        UI_MB=$((b - 32)); UI_MX=$((x - 32)); UI_MY=$((y - 32))
                        case "$UI_MB" in
                            3) continue ;;                 # puszczenie przycisku
                            64) UI_MB=4 ;; 65) UI_MB=5 ;;  # kolko
                        esac
                        UI_KEY=MOUSE; return ;;
                    [0-9])
                        # sekwencje typu ESC [ 5 ~
                        T="$S"
                        while true; do ui_getc; [ -z "$UI_C" ] && break; [ "$UI_C" = "~" ] && break; T="$T$UI_C"; done
                        case "$T" in
                            1|7) UI_KEY=HOME ;; 4|8) UI_KEY=END ;;
                            5) UI_KEY=PGUP ;; 6) UI_KEY=PGDN ;; *) UI_KEY=OTHER ;;
                        esac ;;
                    *) UI_KEY=OTHER ;;
                esac
                stty min 1 time 0 </dev/tty 2>/dev/null
                [ "$UI_KEY" = OTHER ] && continue
                return ;;
            "")
                # brak terminala (EOF) - nie krec sie w kolko
                _empty=$((_empty + 1)); [ "$_empty" -gt 20 ] && { UI_KEY=ESC; return; }
                continue ;;
            *) UI_KEY=CHAR; UI_CH="$UI_C"; return ;;
        esac
    done
}

# ui_header "Tytul" ["podtytul"] - czysci okno i rysuje naglowek
ui_header() {
    ui_size
    printf '\033[0m\033[2J\033[H'
    _t=" $1"
    printf '%s%-*.*s%s\n' "$UI_C_TITLE" "$UI_COLS" "$UI_COLS" "$_t" "$UI_C_OFF"
    if [ -n "$2" ]; then
        printf '%s %-*.*s%s\n' "$UI_C_DIM" $((UI_COLS - 1)) $((UI_COLS - 1)) "$2" "$UI_C_OFF"
    else
        printf '\n'
    fi
}

# Lista do wyboru.
#   ui_list "Tytul" "Podtytul" "Podpowiedz" MULTI < plik_z_pozycjami
# (pozycje przez przekierowanie z pliku lub here-doc - NIE przez potok "|",
#  bo wtedy ui_list dziala w podpowloce i wynik UI_SEL/UI_MARKED ginie)
# Pozycje: jedna na linie, "-" = separator. Pozycje zaczynajace sie od "~" sa
# nieaktywne. Wynik: UI_SEL = numer wybranej pozycji (od 1), 0 = anulowano.
# Tryb MULTI=1: Spacja/klik zaznacza; UI_MARKED = numery oddzielone spacjami,
# Enter zatwierdza.
_ui_type() { expr substr "$_types" "$1" 1; }   # a = aktywna, - separator, ~ nieaktywna

_ui_render() {
    printf '%s\n' "$_items" | awk -v cur="$_cur" -v top="$_top" -v vis="$_vis" -v cols="$UI_COLS" \
        -v multi="$_multi" -v marked="$UI_MARKED" -v csel="$UI_C_SEL" -v ctext="$UI_C_TEXT" \
        -v cdim="$UI_C_DIM" -v coff="$UI_C_OFF" '
    NR >= top && NR < top + vis {
        printf "\033[%d;1H", NR - top + 3
        if ($0 == "-") { s = ""; for (i = 2; i < cols; i++) s = s "-"; printf "%s %s%s", cdim, s, coff; next }
        lab = $0; dis = 0
        if (substr(lab, 1, 1) == "~") { lab = substr(lab, 2); dis = 1 }
        mk = ""
        if (multi == 1) mk = (index(marked, " " NR " ") ? "[x] " : "[ ] ")
        txt = " " mk lab
        if (length(txt) > cols) txt = substr(txt, 1, cols)
        if (NR == cur) printf "%s%-" cols "s%s", csel, txt, coff
        else printf "%s%s%s", (dis ? cdim : ctext), txt, coff
    }'
}

ui_list() {
    _title="$1"; _sub="$2"; _hint="$3"; _multi="${4:-0}"
    _items=$(cat)
    _n=0; _types=""
    if [ -n "$_items" ]; then
        _n=$(printf '%s\n' "$_items" | grep -c '')
        _types=$(printf '%s\n' "$_items" | awk '{ if ($0 == "-") printf "-"; else if (substr($0,1,1) == "~") printf "~"; else printf "a" }')
    fi
    _cur=1; _top=1
    UI_MARKED=" "
    while [ "$_cur" -le "$_n" ] && [ "$(_ui_type $_cur)" != a ]; do _cur=$((_cur + 1)); done
    [ "$_cur" -gt "$_n" ] && _cur=0
    while true; do
        ui_header "$_title" "$_sub"
        _vis=$((UI_ROWS - 4)); [ "$_vis" -lt 1 ] && _vis=1
        [ "$_cur" -ge 1 ] && [ "$_cur" -lt "$_top" ] && _top=$_cur
        [ "$_cur" -ge $((_top + _vis)) ] && _top=$((_cur - _vis + 1))
        _ui_render
        printf '\033[%d;1H%s%-.*s%s' "$UI_ROWS" "$UI_C_HINT" $((UI_COLS - 1)) "$_hint" "$UI_C_OFF"
        ui_key
        case "$UI_KEY" in
            UP|DOWN|PGUP|PGDN|HOME|END)
                _old=$_cur; _d=1; _step=1
                case "$UI_KEY" in
                    UP) _d=-1 ;;
                    PGUP) _d=-1; _step=$_vis ;;
                    PGDN) _step=$_vis ;;
                    HOME) _cur=0 ;;
                    END) _cur=$((_n + 1)); _d=-1 ;;
                esac
                _new=$_cur; _k=0
                while [ "$_k" -lt "$_step" ]; do
                    _try=$((_new + _d))
                    while [ "$_try" -ge 1 ] && [ "$_try" -le "$_n" ] && [ "$(_ui_type $_try)" != a ]; do _try=$((_try + _d)); done
                    if [ "$_try" -lt 1 ] || [ "$_try" -gt "$_n" ]; then break; fi
                    _new=$_try; _k=$((_k + 1))
                done
                if [ "$_new" -ge 1 ] && [ "$_new" -le "$_n" ]; then _cur=$_new; else _cur=$_old; fi ;;
            ENTER)
                [ "$_cur" -ge 1 ] || { UI_SEL=0; return 1; }
                UI_SEL=$_cur
                [ "$_multi" = 1 ] && UI_SEL=1
                return 0 ;;
            ESC)
                UI_SEL=0; UI_MARKED=" "; return 1 ;;
            LEFT)
                [ "$_multi" = 1 ] && continue
                UI_SEL=0; UI_MARKED=" "; return 1 ;;
            CHAR)
                case "$UI_CH" in q|Q) UI_SEL=0; UI_MARKED=" "; return 1 ;; esac ;;
            SPACE)
                [ "$_cur" -ge 1 ] || continue
                if [ "$_multi" = 1 ]; then
                    case "$UI_MARKED" in *" $_cur "*) UI_MARKED=$(echo "$UI_MARKED" | sed "s/ $_cur / /") ;;
                                         *) UI_MARKED="$UI_MARKED$_cur " ;; esac
                else
                    UI_SEL=$_cur; return 0
                fi ;;
            MOUSE)
                case "$UI_MB" in
                    4) [ "$_top" -gt 1 ] && _top=$((_top - 1)); [ "$_cur" -ge $((_top + _vis)) ] && _cur=$((_top + _vis - 1)) ;;
                    5) [ $((_top + _vis)) -le "$_n" ] && _top=$((_top + 1)); [ "$_cur" -lt "$_top" ] && _cur=$_top ;;
                    0|2)
                        _idx=$((_top + UI_MY - 3))
                        if [ "$UI_MY" -ge 3 ] && [ "$_idx" -le "$_n" ] && [ "$_idx" -lt $((_top + _vis)) ]; then
                            if [ "$(_ui_type $_idx)" = a ]; then
                                _cur=$_idx
                                if [ "$_multi" = 1 ]; then
                                    case "$UI_MARKED" in *" $_cur "*) UI_MARKED=$(echo "$UI_MARKED" | sed "s/ $_cur / /") ;;
                                                         *) UI_MARKED="$UI_MARKED$_cur " ;; esac
                                else
                                    UI_SEL=$_cur; return 0
                                fi
                            fi
                        elif [ "$UI_MY" = "$UI_ROWS" ]; then
                            # klik w linie podpowiedzi = zatwierdz (lub zamknij)
                            if [ "$_multi" = 1 ]; then UI_SEL=1; return 0; fi
                            UI_SEL=0; return 1
                        fi ;;
                esac ;;
        esac
    done
}

# ui_input "Tytul" "Pytanie" [wartosc domyslna] -> UI_TEXT, status 1 = anulowano (puste)
ui_input() {
    ui_header "$1" ""
    ui_cooked
    printf '\n %s\n' "$2"
    [ -n "$3" ] && printf ' %s(Enter = "%s")%s\n' "$UI_C_DIM" "$3" "$UI_C_OFF"
    printf '%s (empty = cancel)%s\n\n > ' "$UI_C_DIM" "$UI_C_OFF"
    IFS= read -r UI_TEXT </dev/tty
    ui_raw
    [ -z "$UI_TEXT" ] && UI_TEXT="$3"
    [ -n "$UI_TEXT" ]
}

# ui_msg "Tytul" "tekst (moze zawierac \n)" - czeka na klawisz lub klik
ui_msg() {
    ui_header "$1" ""
    printf '\n'
    printf '%b\n' "$2" | sed 's/^/ /'
    printf '\033[%d;1H%s%s%s' "$UI_ROWS" "$UI_C_HINT" " Press any key or click to continue" "$UI_C_OFF"
    ui_key
}

# ui_yesno "Tytul" "Pytanie" -> 0 = tak
ui_yesno() {
    ui_list "$1" "$2" " Enter/click = choose, Esc = No" <<UIEOF
Yes
No
UIEOF
    [ "$UI_SEL" = 1 ]
}

# Wczytaj/zapisz ustawienia uzytkownika (pliki klucz=wartosc w ~/.hamster)
ui_conf_get() {  # plik klucz domyslna
    _v=$(sed -n "s/^$2=//p" "$HAMSTER_DIR/$1" 2>/dev/null | tail -n 1)
    [ -n "$_v" ] && echo "$_v" || echo "$3"
}
ui_conf_set() {  # plik klucz wartosc
    touch "$HAMSTER_DIR/$1"
    grep -v "^$2=" "$HAMSTER_DIR/$1" > "$HAMSTER_DIR/$1.tmp" 2>/dev/null
    echo "$2=$3" >> "$HAMSTER_DIR/$1.tmp"
    mv "$HAMSTER_DIR/$1.tmp" "$HAMSTER_DIR/$1"
}
