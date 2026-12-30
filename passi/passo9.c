/*
 * rubrica.c - Una rubrica telefonica in C con interfaccia a caratteri
 *             in stile DOS: menu, finestre, tasti freccia.
 *
 * Linux/macOS:   gcc -std=c99 -Wall -Wextra -o rubrica rubrica.c
 * Windows MinGW: gcc -std=c99 -Wall -Wextra -o rubrica.exe rubrica.c
 * Windows MSVC:  cl /utf-8 rubrica.c
 * Uso:           ./rubrica amici.rub
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

#define LUNGHEZZA_NOME 32      /* 31 caratteri + terminatore */
#define LUNGHEZZA_TELEFONO 20  /* 19 caratteri + terminatore */
#define CAPACITA_INIZIALE 8
#define VERSIONE_FORMATO 1u

static const char FIRMA[4] = { 'R', 'U', 'B', 'R' };

/* ====================================================================
 * PARTE 1 - La rubrica: dati e operazioni, senza input ne' output
 * ==================================================================== */

typedef struct {
    char nome[LUNGHEZZA_NOME];
    char cognome[LUNGHEZZA_NOME];
    char telefono[LUNGHEZZA_TELEFONO];
} Contatto;

typedef struct {
    Contatto *contatti;   /* array dinamico, ordinato per (cognome, nome) */
    size_t numero;        /* contatti presenti */
    size_t capacita;      /* posti allocati */
    const char *percorso; /* file su disco */
    bool modificata;      /* ci sono modifiche non salvate */
} Rubrica;

typedef enum {
    ESITO_OK,
    ESITO_DUPLICATO,
    ESITO_NON_TROVATO,
    ESITO_MEMORIA
} Esito;

static int confronta_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

/* Vero se 'ago' compare dentro 'pagliaio', ignorando le maiuscole. */
static bool contiene_ci(const char *pagliaio, const char *ago) {
    size_t lung_ago = strlen(ago);
    size_t lung_pagliaio = strlen(pagliaio);
    if (lung_ago > lung_pagliaio) {
        return false;
    }
    for (size_t i = 0; i + lung_ago <= lung_pagliaio; i++) {
        size_t j = 0;
        while (j < lung_ago &&
               tolower((unsigned char)pagliaio[i + j]) ==
               tolower((unsigned char)ago[j])) {
            j++;
        }
        if (j == lung_ago) {
            return true;
        }
    }
    return false;
}

/* Confronta la chiave (cognome, nome) con quella di un contatto. */
static int confronta_chiave(const char *cognome, const char *nome,
                            const Contatto *c) {
    int esito = confronta_ci(cognome, c->cognome);
    if (esito != 0) {
        return esito;
    }
    return confronta_ci(nome, c->nome);
}

static int confronta_contatti(const void *a, const void *b) {
    const Contatto *ca = a;
    return confronta_chiave(ca->cognome, ca->nome, b);
}

static void rubrica_inizializza(Rubrica *r, const char *percorso) {
    r->contatti = NULL;
    r->numero = 0;
    r->capacita = 0;
    r->percorso = percorso;
    r->modificata = false;
}

static void rubrica_libera(Rubrica *r) {
    free(r->contatti);
    r->contatti = NULL;
    r->numero = 0;
    r->capacita = 0;
}

static bool rubrica_assicura_capacita(Rubrica *r, size_t richiesta) {
    if (richiesta <= r->capacita) {
        return true;
    }
    size_t nuova = r->capacita == 0 ? CAPACITA_INIZIALE : r->capacita;
    while (nuova < richiesta) {
        nuova *= 2;
    }
    Contatto *spazio = realloc(r->contatti, nuova * sizeof(Contatto));
    if (spazio == NULL) {
        return false; /* r->contatti resta valido */
    }
    r->contatti = spazio;
    r->capacita = nuova;
    return true;
}

/*
 * Ricerca binaria. Restituisce la posizione del contatto se esiste
 * (*trovato = true), altrimenti la posizione in cui andrebbe inserito
 * per mantenere l'ordine (*trovato = false).
 */
static size_t rubrica_posizione(const Rubrica *r, const char *cognome,
                                const char *nome, bool *trovato) {
    size_t basso = 0;
    size_t alto = r->numero; /* intervallo semiaperto [basso, alto) */

    *trovato = false;
    while (basso < alto) {
        size_t centro = basso + (alto - basso) / 2;
        int esito = confronta_chiave(cognome, nome, &r->contatti[centro]);
        if (esito == 0) {
            *trovato = true;
            return centro;
        }
        if (esito < 0) {
            alto = centro;
        } else {
            basso = centro + 1;
        }
    }
    return basso;
}

static Esito rubrica_aggiungi(Rubrica *r, const char *nome,
                              const char *cognome, const char *telefono) {
    bool trovato;
    size_t pos = rubrica_posizione(r, cognome, nome, &trovato);
    if (trovato) {
        return ESITO_DUPLICATO;
    }
    if (!rubrica_assicura_capacita(r, r->numero + 1)) {
        return ESITO_MEMORIA;
    }
    /* Apre un buco in posizione 'pos' spostando la coda di un posto. */
    memmove(&r->contatti[pos + 1], &r->contatti[pos],
            (r->numero - pos) * sizeof(Contatto));

    Contatto *c = &r->contatti[pos];
    memset(c, 0, sizeof(*c)); /* niente byte casuali nel file */
    strcpy(c->nome, nome);
    strcpy(c->cognome, cognome);
    strcpy(c->telefono, telefono);
    r->numero++;
    r->modificata = true;
    return ESITO_OK;
}

static Esito rubrica_modifica(Rubrica *r, const char *nome,
                              const char *cognome, const char *telefono) {
    bool trovato;
    size_t pos = rubrica_posizione(r, cognome, nome, &trovato);
    if (!trovato) {
        return ESITO_NON_TROVATO;
    }
    memset(r->contatti[pos].telefono, 0, LUNGHEZZA_TELEFONO);
    strcpy(r->contatti[pos].telefono, telefono);
    r->modificata = true;
    return ESITO_OK;
}

static Esito rubrica_elimina(Rubrica *r, const char *nome,
                             const char *cognome) {
    bool trovato;
    size_t pos = rubrica_posizione(r, cognome, nome, &trovato);
    if (!trovato) {
        return ESITO_NON_TROVATO;
    }
    /* Chiude il buco spostando la coda indietro di un posto. */
    memmove(&r->contatti[pos], &r->contatti[pos + 1],
            (r->numero - pos - 1) * sizeof(Contatto));
    r->numero--;
    r->modificata = true;
    return ESITO_OK;
}

static bool contatto_corrisponde(const Contatto *c, const char *testo) {
    return contiene_ci(c->nome, testo) ||
           contiene_ci(c->cognome, testo) ||
           contiene_ci(c->telefono, testo);
}

static bool rubrica_salva(Rubrica *r) {
    FILE *f = fopen(r->percorso, "wb");
    if (f == NULL) {
        return false;
    }
    uint32_t versione = VERSIONE_FORMATO;
    uint32_t numero = (uint32_t)r->numero;

    bool ok = fwrite(FIRMA, sizeof(FIRMA), 1, f) == 1 &&
              fwrite(&versione, sizeof(versione), 1, f) == 1 &&
              fwrite(&numero, sizeof(numero), 1, f) == 1;
    if (ok && r->numero > 0) {
        ok = fwrite(r->contatti, sizeof(Contatto), r->numero, f) ==
             r->numero;
    }
    if (fclose(f) != 0) {
        ok = false;
    }
    if (ok) {
        r->modificata = false;
    }
    return ok;
}

static bool rubrica_carica(Rubrica *r) {
    FILE *f = fopen(r->percorso, "rb");
    if (f == NULL) {
        return true; /* file assente: rubrica vuota */
    }

    char firma[4];
    uint32_t versione = 0;
    uint32_t numero = 0;
    bool ok = fread(firma, sizeof(firma), 1, f) == 1 &&
              memcmp(firma, FIRMA, sizeof(FIRMA)) == 0 &&
              fread(&versione, sizeof(versione), 1, f) == 1 &&
              versione == VERSIONE_FORMATO &&
              fread(&numero, sizeof(numero), 1, f) == 1;

    if (ok && numero > 0) {
        ok = rubrica_assicura_capacita(r, numero) &&
             fread(r->contatti, sizeof(Contatto), numero, f) == numero;
    }
    fclose(f);
    if (!ok) {
        return false;
    }

    r->numero = numero;
    /* Non ci fidiamo del file: terminatori e ordine vanno garantiti. */
    for (size_t i = 0; i < r->numero; i++) {
        r->contatti[i].nome[LUNGHEZZA_NOME - 1] = '\0';
        r->contatti[i].cognome[LUNGHEZZA_NOME - 1] = '\0';
        r->contatti[i].telefono[LUNGHEZZA_TELEFONO - 1] = '\0';
    }
    if (r->numero > 1) { /* con zero contatti l'array e' NULL */
        qsort(r->contatti, r->numero, sizeof(Contatto), confronta_contatti);
    }
    return true;
}

/* ---------- Validazione ---------- */

/* Cifre, con un '+' facoltativo in testa: 3331234567, +39021234567. */
static bool telefono_valido(const char *s) {
    if (*s == '+') {
        s++;
    }
    if (*s == '\0') {
        return false;
    }
    for (; *s != '\0'; s++) {
        if (!isdigit((unsigned char)*s)) {
            return false;
        }
    }
    return true;
}

/*
 * Restituisce NULL se i campi sono validi, altrimenti il messaggio
 * di errore. 'telefono' puo' essere NULL quando non serve.
 */
static const char *errore_campi(const char *nome, const char *cognome,
                                const char *telefono) {
    if (nome[0] == '\0' || cognome[0] == '\0') {
        return "Nome e cognome sono obbligatori.";
    }
    if (strlen(nome) >= LUNGHEZZA_NOME ||
        strlen(cognome) >= LUNGHEZZA_NOME) {
        return "Nome o cognome troppo lungo (massimo 31 caratteri).";
    }
    if (telefono != NULL) {
        if (strlen(telefono) >= LUNGHEZZA_TELEFONO) {
            return "Numero troppo lungo (massimo 19 caratteri).";
        }
        if (!telefono_valido(telefono)) {
            return "Numero non valido: solo cifre, con un + facoltativo "
                   "all'inizio.";
        }
    }
    return NULL;
}

static const char *testo_esito(Esito esito) {
    switch (esito) {
    case ESITO_DUPLICATO:
        return "Contatto già presente.";
    case ESITO_NON_TROVATO:
        return "Contatto non trovato.";
    case ESITO_MEMORIA:
        return "Memoria esaurita.";
    case ESITO_OK:
        break;
    }
    return "";
}

/* ====================================================================
 * PARTE 2 - Il terminale: l'unica parte che dipende dal sistema
 * ==================================================================== */

enum {
    TASTO_SU = 1000,
    TASTO_GIU,
    TASTO_PAGSU,
    TASTO_PAGGIU,
    TASTO_HOME,
    TASTO_FINE,
    TASTO_CANC,
    TASTO_INVIO,
    TASTO_ESC,
    TASTO_BACKSPACE,
    TASTO_TAB,
    TASTO_CHIUSO,  /* la tastiera non c'e' piu' (terminale chiuso) */
    TASTO_NESSUNO  /* sequenza non riconosciuta: da ignorare */
};

static bool g_tui_attiva = false;
static bool g_input_chiuso = false;
static int g_righe = 25;
static int g_colonne = 80;

#ifdef _WIN32

static DWORD g_modo_uscita;
static DWORD g_modo_ingresso;
static UINT g_codepage;

static bool terminale_interattivo(void) {
    return _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
}

static void terminale_modo_grezzo(bool attiva) {
    HANDLE uscita = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE ingresso = GetStdHandle(STD_INPUT_HANDLE);
    if (attiva) {
        GetConsoleMode(uscita, &g_modo_uscita);
        GetConsoleMode(ingresso, &g_modo_ingresso);
        /* Senza ENABLE_PROCESSED_INPUT (0x0001) Ctrl+C e' un tasto. */
        SetConsoleMode(ingresso, g_modo_ingresso & ~(DWORD)0x0001);
        g_codepage = GetConsoleOutputCP();
        /* 0x0004 = ENABLE_VIRTUAL_TERMINAL_PROCESSING: sequenze ANSI */
        SetConsoleMode(uscita, g_modo_uscita | 0x0004);
        SetConsoleOutputCP(65001); /* UTF-8, per le cornici */
    } else {
        SetConsoleMode(uscita, g_modo_uscita);
        SetConsoleMode(ingresso, g_modo_ingresso);
        SetConsoleOutputCP(g_codepage);
    }
}

static void terminale_dimensioni(void) {
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE uscita = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleScreenBufferInfo(uscita, &info)) {
        g_righe = info.srWindow.Bottom - info.srWindow.Top + 1;
        g_colonne = info.srWindow.Right - info.srWindow.Left + 1;
    }
}

static int leggi_tasto(void) {
    int c = _getch();
    if (c == 0 || c == 0xE0) { /* tasto speciale: segue un altro codice */
        switch (_getch()) {
        case 72: return TASTO_SU;
        case 80: return TASTO_GIU;
        case 73: return TASTO_PAGSU;
        case 81: return TASTO_PAGGIU;
        case 71: return TASTO_HOME;
        case 79: return TASTO_FINE;
        case 83: return TASTO_CANC;
        default: return TASTO_NESSUNO;
        }
    }
    switch (c) {
    case 13: return TASTO_INVIO;
    case 27: return TASTO_ESC;
    case 3:  return TASTO_ESC; /* Ctrl+C */
    case 8:  return TASTO_BACKSPACE;
    case 9:  return TASTO_TAB;
    default: return c;
    }
}

#else /* Linux, macOS e gli altri sistemi POSIX */

static struct termios g_termios_originale;

static bool terminale_interattivo(void) {
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
}

static void terminale_modo_grezzo(bool attiva) {
    if (attiva) {
        tcgetattr(STDIN_FILENO, &g_termios_originale);
        struct termios grezzo = g_termios_originale;
        /* Niente eco, niente attesa dell'Invio, Ctrl+C come tasto. */
        grezzo.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
        grezzo.c_iflag &= ~(tcflag_t)(IXON);
        grezzo.c_cc[VMIN] = 1;
        grezzo.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &grezzo);
    } else {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_termios_originale);
    }
}

static void terminale_dimensioni(void) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 &&
        ws.ws_row > 0 && ws.ws_col > 0) {
        g_righe = ws.ws_row;
        g_colonne = ws.ws_col;
    }
}

/* Legge un byte. attesa < 0: aspetta per sempre; altrimenti decimi di s. */
static int leggi_byte(int attesa) {
    struct termios t;
    tcgetattr(STDIN_FILENO, &t);
    t.c_cc[VMIN] = attesa < 0 ? 1 : 0;
    t.c_cc[VTIME] = attesa < 0 ? 0 : (cc_t)attesa;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);

    unsigned char c;
    return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
}

/*
 * I tasti speciali arrivano come sequenze che iniziano con ESC:
 * freccia su = ESC [ A, PagGiu = ESC [ 6 ~, e cosi' via. Un ESC
 * non seguito da nulla entro un decimo di secondo e' il tasto Esc.
 */
static int leggi_tasto(void) {
    int c = leggi_byte(-1);
    if (c < 0) {
        g_input_chiuso = true;
        return TASTO_CHIUSO;
    }
    if (c == 27) {
        int c1 = leggi_byte(1);
        if (c1 < 0) {
            return TASTO_ESC;
        }
        if (c1 != '[' && c1 != 'O') {
            return TASTO_NESSUNO;
        }
        int c2 = leggi_byte(1);
        if (c2 >= '0' && c2 <= '9') {
            int numero = c2 - '0';
            int c3;
            while ((c3 = leggi_byte(1)) >= '0' && c3 <= '9') {
                numero = numero * 10 + (c3 - '0');
            }
            while (c3 >= 0 && c3 != '~' && !isalpha(c3)) {
                c3 = leggi_byte(1); /* scarta eventuali modificatori */
            }
            switch (numero) {
            case 1: case 7: return TASTO_HOME;
            case 4: case 8: return TASTO_FINE;
            case 3: return TASTO_CANC;
            case 5: return TASTO_PAGSU;
            case 6: return TASTO_PAGGIU;
            default: return TASTO_NESSUNO;
            }
        }
        switch (c2) {
        case 'A': return TASTO_SU;
        case 'B': return TASTO_GIU;
        case 'H': return TASTO_HOME;
        case 'F': return TASTO_FINE;
        default: return TASTO_NESSUNO;
        }
    }
    switch (c) {
    case '\r': case '\n': return TASTO_INVIO;
    case 127: case 8: return TASTO_BACKSPACE;
    case '\t': return TASTO_TAB;
    case 3: return TASTO_ESC; /* Ctrl+C */
    default: return c;
    }
}

#endif

static void tui_ferma(void) {
    if (!g_tui_attiva) {
        return;
    }
    /* Colori normali, cursore visibile, ritorno allo schermo di prima. */
    printf("\x1b[0m\x1b[?25h\x1b[?1049l");
    fflush(stdout);
    terminale_modo_grezzo(false);
    g_tui_attiva = false;
}

static void tui_avvia(void) {
    terminale_modo_grezzo(true);
    g_tui_attiva = true;
    atexit(tui_ferma);
    /* Schermo alternativo (come gli editor) e cursore nascosto. */
    printf("\x1b[?1049h\x1b[?25l");
}

/* ====================================================================
 * PARTE 3 - Disegno: colori, cornici, finestre
 * ==================================================================== */

/* Codici colore ANSI: testo 30-37 (90-97 chiari), sfondo 40-47. */
enum {
    NERO = 30, ROSSO = 31, VERDE = 32, GIALLO = 33,
    BLU = 34, MAGENTA = 35, CIANO = 36, GRIGIO = 37,
    GIALLO_CHIARO = 93, BIANCO = 97
};
#define SFONDO(colore) ((colore) + 10)

static void vai(int riga, int colonna) {
    printf("\x1b[%d;%dH", riga, colonna);
}

static void colore(int testo, int sfondo) {
    printf("\x1b[0;%d;%dm", testo, sfondo);
}

static void cursore(bool visibile) {
    printf(visibile ? "\x1b[?25h" : "\x1b[?25l");
}

static void ripeti(const char *s, int volte) {
    for (int i = 0; i < volte; i++) {
        fputs(s, stdout);
    }
}

/* Colonne occupate a schermo: i byte di continuazione UTF-8 non contano. */
static int larghezza_testo(const char *s) {
    int n = 0;
    for (; *s != '\0'; s++) {
        if (((unsigned char)*s & 0xC0) != 0x80) {
            n++;
        }
    }
    return n;
}

/* Scrive 's' in esattamente 'larghezza' colonne: tronca o riempie. */
static void scrivi_largo(const char *s, int larghezza) {
    int colonne = 0;
    while (*s != '\0') {
        bool inizio = ((unsigned char)*s & 0xC0) != 0x80;
        if (inizio && colonne == larghezza) {
            break;
        }
        if (inizio) {
            colonne++;
        }
        putchar(*s);
        s++;
    }
    ripeti(" ", larghezza - colonne);
}

static void scrivi_centrato(int riga, int colonna, int larghezza,
                            const char *s) {
    int spazio = larghezza - larghezza_testo(s);
    vai(riga, colonna + (spazio > 0 ? spazio / 2 : 0));
    fputs(s, stdout);
}

/*
 * Finestra con cornice doppia, titolo e ombra. (riga, colonna) e'
 * l'angolo in alto a sinistra, 'alt' e 'larg' comprendono la cornice.
 */
static void finestra(int riga, int colonna, int alt, int larg,
                     const char *titolo, int testo, int sfondo) {
    colore(testo, sfondo);
    vai(riga, colonna);
    fputs("╔", stdout);
    ripeti("═", larg - 2);
    fputs("╗", stdout);
    for (int i = 1; i < alt - 1; i++) {
        vai(riga + i, colonna);
        fputs("║", stdout);
        ripeti(" ", larg - 2);
        fputs("║", stdout);
    }
    vai(riga + alt - 1, colonna);
    fputs("╚", stdout);
    ripeti("═", larg - 2);
    fputs("╝", stdout);

    if (titolo != NULL) {
        int lung = larghezza_testo(titolo) + 2;
        vai(riga, colonna + (larg - lung) / 2);
        printf(" %s ", titolo);
    }

    /* Ombra: due colonne a destra e una riga sotto, spostate di uno. */
    colore(NERO, SFONDO(NERO));
    for (int i = 1; i < alt; i++) {
        vai(riga + i, colonna + larg);
        fputs("  ", stdout);
    }
    vai(riga + alt, colonna + 2);
    ripeti(" ", larg);
    colore(testo, sfondo);
}

static void barra_stato(const char *testo) {
    colore(NERO, SFONDO(GRIGIO));
    vai(g_righe, 1);
    putchar(' ');
    scrivi_largo(testo, g_colonne - 1);
}

/* Sfondo a retino, barra del titolo in alto e barra di stato in basso. */
static void scrivania(const Rubrica *r, const char *stato) {
    terminale_dimensioni();

    char destra[64];
    sprintf(destra, "%lu contatti ", (unsigned long)r->numero);
    int larg_destra = larghezza_testo(destra);

    colore(NERO, SFONDO(GRIGIO));
    vai(1, 1);
    fputs(" RUBRICA TELEFONICA ", stdout);
    colore(ROSSO, SFONDO(GRIGIO));
    fputs(r->modificata ? "* " : "  ", stdout);
    colore(NERO, SFONDO(GRIGIO));
    scrivi_largo(r->percorso, g_colonne - 22 - larg_destra);
    fputs(destra, stdout);

    colore(BLU, SFONDO(GRIGIO));
    for (int riga = 2; riga < g_righe; riga++) {
        vai(riga, 1);
        ripeti("░", g_colonne);
    }
    barra_stato(stato);
}

/* ====================================================================
 * PARTE 4 - Finestre di dialogo: messaggio, conferma, modulo
 * ==================================================================== */

static void messaggio(const char *titolo, const char *testo, bool errore) {
    int larg = larghezza_testo(testo) + 6;
    if (larg < 34) {
        larg = 34;
    }
    int riga = g_righe / 2 - 2;
    int colonna = (g_colonne - larg) / 2 + 1;
    int sfondo = errore ? SFONDO(ROSSO) : SFONDO(CIANO);
    int testo_col = errore ? BIANCO : NERO;

    cursore(false);
    finestra(riga, colonna, 5, larg, titolo, testo_col, sfondo);
    scrivi_centrato(riga + 1, colonna, larg, testo);
    colore(errore ? GIALLO_CHIARO : BLU, sfondo);
    scrivi_centrato(riga + 3, colonna, larg, "Premi un tasto");
    fflush(stdout);

    int tasto;
    do {
        tasto = leggi_tasto();
    } while (tasto == TASTO_NESSUNO);
}

/* Restituisce 1 per Si', 0 per No, -1 per Esc (annulla). */
static int domanda(const char *titolo, const char *testo,
                   bool annullabile) {
    const char *scelte = annullabile ? "[S] Sì    [N] No    [Esc] Annulla"
                                     : "[S] Sì    [N] No";
    int larg = larghezza_testo(testo);
    if (larg < larghezza_testo(scelte)) {
        larg = larghezza_testo(scelte);
    }
    larg += 6;
    int riga = g_righe / 2 - 2;
    int colonna = (g_colonne - larg) / 2 + 1;

    cursore(false);
    finestra(riga, colonna, 5, larg, titolo, NERO, SFONDO(GRIGIO));
    scrivi_centrato(riga + 1, colonna, larg, testo);
    colore(ROSSO, SFONDO(GRIGIO));
    scrivi_centrato(riga + 3, colonna, larg, scelte);
    fflush(stdout);

    for (;;) {
        int tasto = leggi_tasto();
        if (tasto == 's' || tasto == 'S') {
            return 1;
        }
        if (tasto == 'n' || tasto == 'N') {
            return 0;
        }
        if (tasto == TASTO_ESC || tasto == TASTO_CHIUSO) {
            return annullabile ? -1 : 0;
        }
    }
}

typedef struct {
    const char *etichetta;
    char *testo;       /* buffer da riempire (puo' contenere un valore) */
    size_t dimensione; /* dimensione del buffer, terminatore compreso */
    bool sola_lettura;
} Campo;

static void togli_spazi_esterni(char *s) {
    size_t inizio = 0;
    while (s[inizio] == ' ') {
        inizio++;
    }
    size_t lung = strlen(s + inizio);
    memmove(s, s + inizio, lung + 1);
    while (lung > 0 && s[lung - 1] == ' ') {
        s[--lung] = '\0';
    }
}

static int campo_successivo(const Campo *campi, int n, int attuale,
                            int passo) {
    int i = attuale;
    do {
        i = (i + passo + n) % n;
    } while (campi[i].sola_lettura && i != attuale);
    return i;
}

/*
 * Modulo a campi di testo. Invio o Tab passano al campo successivo,
 * Invio sull'ultimo conferma, Esc annulla. 'iniziale' e' il campo da
 * cui partire. Restituisce true se l'utente ha confermato.
 */
static bool modulo(const char *titolo, Campo *campi, int n, int iniziale) {
    const int larg_etichetta = 11;
    const int larg_campo = LUNGHEZZA_NOME;
    const int larg = larg_etichetta + larg_campo + 6;
    const int alt = n * 2 + 3;
    int riga = (g_righe - alt) / 2 + 1;
    int colonna = (g_colonne - larg) / 2 + 1;

    int ultimo = n - 1;
    while (ultimo > 0 && campi[ultimo].sola_lettura) {
        ultimo--;
    }
    int attivo = iniziale;
    if (campi[attivo].sola_lettura) {
        attivo = campo_successivo(campi, n, attivo, 1);
    }

    barra_stato("Invio Conferma   Tab/\xE2\x86\x91\xE2\x86\x93 Cambia campo"
                "   Esc Annulla");
    for (;;) {
        finestra(riga, colonna, alt, larg, titolo, NERO, SFONDO(GRIGIO));
        for (int i = 0; i < n; i++) {
            int r = riga + 2 + i * 2;
            colore(NERO, SFONDO(GRIGIO));
            vai(r, colonna + 3);
            scrivi_largo(campi[i].etichetta, larg_etichetta);
            if (campi[i].sola_lettura) {
                colore(BLU, SFONDO(GRIGIO));
            } else if (i == attivo) {
                colore(BIANCO, SFONDO(BLU));
            } else {
                colore(GRIGIO, SFONDO(BLU));
            }
            scrivi_largo(campi[i].testo, larg_campo);
        }
        vai(riga + 2 + attivo * 2, colonna + 3 + larg_etichetta +
                                   larghezza_testo(campi[attivo].testo));
        colore(BIANCO, SFONDO(BLU));
        cursore(true);
        fflush(stdout);

        Campo *c = &campi[attivo];
        size_t lung = strlen(c->testo);
        int tasto = leggi_tasto();

        if (tasto == TASTO_ESC || tasto == TASTO_CHIUSO) {
            cursore(false);
            return false;
        } else if (tasto == TASTO_INVIO && attivo == ultimo) {
            cursore(false);
            for (int i = 0; i < n; i++) {
                if (!campi[i].sola_lettura) {
                    togli_spazi_esterni(campi[i].testo);
                }
            }
            return true;
        } else if (tasto == TASTO_INVIO || tasto == TASTO_TAB ||
                   tasto == TASTO_GIU) {
            attivo = campo_successivo(campi, n, attivo, 1);
        } else if (tasto == TASTO_BACKSPACE) {
            if (lung > 0) {
                c->testo[lung - 1] = '\0';
            }
        } else if (tasto == TASTO_SU) {
            attivo = campo_successivo(campi, n, attivo, -1);
        } else if (tasto >= 32 && tasto <= 126) {
            /* Solo ASCII stampabile: niente lettere accentate. */
            if (lung + 1 < c->dimensione) {
                c->testo[lung] = (char)tasto;
                c->testo[lung + 1] = '\0';
            }
        }
    }
}

/* ====================================================================
 * PARTE 5 - Le funzioni del menu
 * ==================================================================== */

static void azione_aggiungi(Rubrica *r) {
    char nome[LUNGHEZZA_NOME] = "";
    char cognome[LUNGHEZZA_NOME] = "";
    char telefono[LUNGHEZZA_TELEFONO] = "";
    Campo campi[] = {
        { "Nome",     nome,     sizeof(nome),     false },
        { "Cognome",  cognome,  sizeof(cognome),  false },
        { "Telefono", telefono, sizeof(telefono), false }
    };

    int campo = 0; /* dopo un errore si riparte dal campo sbagliato */
    for (;;) {
        scrivania(r, "");
        if (!modulo("Nuovo contatto", campi, 3, campo)) {
            return;
        }
        const char *errore = errore_campi(nome, cognome, telefono);
        campo = errore_campi(nome, cognome, NULL) == NULL ? 2 : 0;
        if (errore == NULL) {
            campo = 0; /* un doppione si corregge dal nome */
            Esito esito = rubrica_aggiungi(r, nome, cognome, telefono);
            if (esito == ESITO_OK) {
                messaggio("Fatto", "Contatto aggiunto.", false);
                return;
            }
            errore = testo_esito(esito);
        }
        messaggio("Errore", errore, true);
        if (g_input_chiuso) {
            return;
        }
        /* I campi restano compilati: l'utente corregge e riprova. */
    }
}

static void azione_modifica(Rubrica *r, size_t indice) {
    Contatto copia = r->contatti[indice];
    char telefono[LUNGHEZZA_TELEFONO];
    strcpy(telefono, copia.telefono);
    Campo campi[] = {
        { "Nome",     copia.nome,    sizeof(copia.nome),    true },
        { "Cognome",  copia.cognome, sizeof(copia.cognome), true },
        { "Telefono", telefono,      sizeof(telefono),      false }
    };

    for (;;) {
        if (!modulo("Modifica numero", campi, 3, 2)) {
            return;
        }
        const char *errore =
            errore_campi(copia.nome, copia.cognome, telefono);
        if (errore == NULL) {
            rubrica_modifica(r, copia.nome, copia.cognome, telefono);
            return;
        }
        messaggio("Errore", errore, true);
        if (g_input_chiuso) {
            return;
        }
    }
}

static bool azione_elimina(Rubrica *r, size_t indice) {
    Contatto copia = r->contatti[indice];
    char testo[2 * LUNGHEZZA_NOME + 16];
    sprintf(testo, "Eliminare %s %s?", copia.cognome, copia.nome);
    if (domanda("Conferma", testo, false) != 1) {
        return false;
    }
    rubrica_elimina(r, copia.nome, copia.cognome);
    return true;
}

typedef enum { SFOGLIA_ELENCO, SFOGLIA_ELIMINA } ModoSfoglia;

/* Riempie 'indici' con le posizioni dei contatti che passano il filtro. */
static size_t filtra(const Rubrica *r, const char *filtro, size_t *indici) {
    size_t n = 0;
    for (size_t i = 0; i < r->numero; i++) {
        if (filtro == NULL ||
            contatto_corrisponde(&r->contatti[i], filtro)) {
            indici[n++] = i;
        }
    }
    return n;
}

/*
 * Elenco scorrevole con barra di selezione. In modo ELENCO Invio
 * modifica il numero e Canc elimina; in modo ELIMINA Invio elimina.
 */
static void sfoglia(Rubrica *r, const char *titolo, const char *filtro,
                    ModoSfoglia modo) {
    size_t *indici = malloc((r->numero + 1) * sizeof(size_t));
    if (indici == NULL) {
        messaggio("Errore", "Memoria esaurita.", true);
        return;
    }
    size_t selezione = 0;
    size_t primo = 0; /* prima riga visibile */

    for (;;) {
        size_t n = filtra(r, filtro, indici);
        scrivania(r, modo == SFOGLIA_ELIMINA
            ? "\xE2\x86\x91\xE2\x86\x93 Sposta   Invio Elimina   Esc Menu"
            : "\xE2\x86\x91\xE2\x86\x93 Sposta   Invio Modifica numero"
              "   Canc Elimina   Esc Menu");

        if (n == 0) {
            messaggio(titolo,
                      filtro != NULL ? "Nessun contatto trovato."
                                     : "La rubrica è vuota.",
                      false);
            break;
        }

        const int larg = 60;
        int alt = g_righe - 4;
        if (alt < 5) {
            alt = 5;
        }
        size_t visibili = (size_t)(alt - 2);
        int riga = 3;
        int colonna = (g_colonne - larg) / 2 + 1;

        if (selezione >= n) {
            selezione = n - 1;
        }
        if (selezione < primo) {
            primo = selezione;
        }
        if (selezione >= primo + visibili) {
            primo = selezione - visibili + 1;
        }

        finestra(riga, colonna, alt, larg, titolo, BIANCO, SFONDO(BLU));
        for (size_t i = 0; i < visibili && primo + i < n; i++) {
            const Contatto *c = &r->contatti[indici[primo + i]];
            char intero[2 * LUNGHEZZA_NOME];
            sprintf(intero, "%s %s", c->cognome, c->nome);

            if (primo + i == selezione) {
                colore(NERO, SFONDO(CIANO));
            } else {
                colore(BIANCO, SFONDO(BLU));
            }
            vai(riga + 1 + (int)i, colonna + 1);
            putchar(' ');
            scrivi_largo(intero, 36);
            putchar(' ');
            scrivi_largo(c->telefono, 19);
            putchar(' ');
        }
        char piede[48];
        sprintf(piede, " %lu/%lu ", (unsigned long)(selezione + 1),
                (unsigned long)n);
        colore(GIALLO_CHIARO, SFONDO(BLU));
        vai(riga + alt - 1, colonna + larg - 2 - (int)strlen(piede));
        fputs(piede, stdout);
        fflush(stdout);

        int tasto = leggi_tasto();
        size_t indice = indici[selezione];
        if (tasto == TASTO_ESC || tasto == TASTO_CHIUSO) {
            break;
        } else if (tasto == TASTO_SU) {
            if (selezione > 0) {
                selezione--;
            }
        } else if (tasto == TASTO_GIU) {
            selezione++;
        } else if (tasto == TASTO_PAGSU) {
            selezione = selezione > visibili ? selezione - visibili : 0;
        } else if (tasto == TASTO_PAGGIU) {
            selezione += visibili;
        } else if (tasto == TASTO_HOME) {
            selezione = 0;
        } else if (tasto == TASTO_FINE) {
            selezione = n - 1;
        } else if (tasto == TASTO_CANC ||
                   (tasto == TASTO_INVIO && modo == SFOGLIA_ELIMINA)) {
            azione_elimina(r, indice);
        } else if (tasto == TASTO_INVIO) {
            azione_modifica(r, indice);
        }
        if (g_input_chiuso) {
            break;
        }
    }
    free(indici);
}

static void azione_cerca(Rubrica *r) {
    char testo[LUNGHEZZA_NOME] = "";
    Campo campi[] = { { "Testo", testo, sizeof(testo), false } };

    scrivania(r, "");
    if (!modulo("Cerca per nome, cognome o numero", campi, 1, 0) ||
        testo[0] == '\0') {
        return;
    }
    char titolo[LUNGHEZZA_NOME + 16];
    sprintf(titolo, "Risultati per \"%s\"", testo);
    sfoglia(r, titolo, testo, SFOGLIA_ELENCO);
}

static void azione_salva(Rubrica *r) {
    if (rubrica_salva(r)) {
        messaggio("Fatto", "Rubrica salvata.", false);
    } else {
        messaggio("Errore", "Impossibile salvare il file.", true);
    }
}

/* ====================================================================
 * PARTE 6 - Il menu principale e main
 * ==================================================================== */

enum {
    VOCE_AGGIUNGI, VOCE_ELENCO, VOCE_CERCA, VOCE_MODIFICA,
    VOCE_ELIMINA, VOCE_SALVA, VOCE_ESCI, NUMERO_VOCI
};

static const char *const VOCI[NUMERO_VOCI] = {
    "Aggiungi contatto",
    "Elenco contatti",
    "Cerca",
    "Modifica numero",
    "Elimina contatto",
    "Salva",
    "Esci"
};

/* Mostra il menu e restituisce la voce scelta. */
static int menu_principale(const Rubrica *r, int selezione) {
    const int larg = 32;
    const int alt = NUMERO_VOCI + 4;

    for (;;) {
        scrivania(r, "\xE2\x86\x91\xE2\x86\x93 Sposta   Invio Seleziona"
                     "   1-7 Scelta rapida   Esc Esci");
        int riga = (g_righe - alt) / 2 + 1;
        int colonna = (g_colonne - larg) / 2 + 1;

        finestra(riga, colonna, alt, larg, "Menu", NERO, SFONDO(GRIGIO));
        for (int i = 0; i < NUMERO_VOCI; i++) {
            bool attiva = i == selezione;
            vai(riga + 2 + i, colonna + 2);
            colore(attiva ? NERO : ROSSO, SFONDO(attiva ? VERDE : GRIGIO));
            printf(" %d ", i + 1);
            colore(NERO, SFONDO(attiva ? VERDE : GRIGIO));
            putchar(' ');
            scrivi_largo(VOCI[i], larg - 8);
        }
        cursore(false);
        fflush(stdout);

        int tasto = leggi_tasto();
        if (tasto == TASTO_SU) {
            selezione = (selezione + NUMERO_VOCI - 1) % NUMERO_VOCI;
        } else if (tasto == TASTO_GIU) {
            selezione = (selezione + 1) % NUMERO_VOCI;
        } else if (tasto == TASTO_HOME) {
            selezione = 0;
        } else if (tasto == TASTO_FINE) {
            selezione = NUMERO_VOCI - 1;
        } else if (tasto == TASTO_INVIO) {
            return selezione;
        } else if (tasto >= '1' && tasto < '1' + NUMERO_VOCI) {
            return tasto - '1';
        } else if (tasto == TASTO_ESC || tasto == TASTO_CHIUSO) {
            return VOCE_ESCI;
        }
    }
}

/* Restituisce il codice di uscita del programma. */
static int ciclo_menu(Rubrica *r) {
    int voce = 0;
    tui_avvia();

    for (;;) {
        voce = menu_principale(r, voce);

        if (g_input_chiuso) {
            break; /* terminale chiuso: si esce salvando */
        }
        switch (voce) {
        case VOCE_AGGIUNGI:
            azione_aggiungi(r);
            break;
        case VOCE_ELENCO:
            sfoglia(r, "Elenco contatti", NULL, SFOGLIA_ELENCO);
            break;
        case VOCE_CERCA:
            azione_cerca(r);
            break;
        case VOCE_MODIFICA:
            sfoglia(r, "Scegli il contatto da modificare", NULL,
                    SFOGLIA_ELENCO);
            break;
        case VOCE_ELIMINA:
            sfoglia(r, "Scegli il contatto da eliminare", NULL,
                    SFOGLIA_ELIMINA);
            break;
        case VOCE_SALVA:
            azione_salva(r);
            break;
        case VOCE_ESCI:
            if (!r->modificata) {
                tui_ferma();
                return EXIT_SUCCESS;
            } else {
                int risposta =
                    domanda("Esci", "Salvare le modifiche?", true);
                if (risposta == 0) {
                    tui_ferma();
                    return EXIT_SUCCESS; /* esce senza salvare */
                }
                if (risposta == 1) {
                    if (rubrica_salva(r)) {
                        tui_ferma();
                        return EXIT_SUCCESS;
                    }
                    messaggio("Errore", "Impossibile salvare il file.",
                              true);
                }
            }
            break; /* annullato: si resta nel menu */
        }
        if (g_input_chiuso) {
            break;
        }
    }

    tui_ferma();
    if (r->modificata && !rubrica_salva(r)) {
        fprintf(stderr, "Errore: impossibile salvare '%s'.\n", r->percorso);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <file della rubrica>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!terminale_interattivo()) {
        fprintf(stderr, "Errore: serve un terminale interattivo.\n");
        return EXIT_FAILURE;
    }

    Rubrica rubrica;
    rubrica_inizializza(&rubrica, argv[1]);
    if (!rubrica_carica(&rubrica)) {
        fprintf(stderr, "Errore: '%s' non è una rubrica valida.\n",
                argv[1]);
        rubrica_libera(&rubrica);
        return EXIT_FAILURE;
    }

    int stato = ciclo_menu(&rubrica);
    rubrica_libera(&rubrica);
    return stato;
}
