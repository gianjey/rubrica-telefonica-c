# Rubrica telefonica in C

[English](README.md) · **Italiano**

Una rubrica telefonica per il terminale con interfaccia a caratteri in stile DOS — menu, finestre con cornice e ombra, tasti freccia — scritta in un solo file C99, senza altre librerie oltre a quella standard e alle API della console del sistema operativo.

![Menu principale](docs/img/01-menu.png)

Il programma è il risultato del tutorial *Rubrica telefonica in C passo passo*: la cartella [`passi/`](passi) contiene il programma completo così com'è alla fine di ognuno dei nove passi.

## Cosa fa

- Aggiunge, elenca, cerca, modifica ed elimina contatti (nome, cognome, numero di telefono).
- Tiene i contatti ordinati per cognome e poi per nome, senza distinguere maiuscole e minuscole.
- Cerca un testo dentro nome, cognome o numero.
- Controlla i dati inseriti: nome e cognome obbligatori, numeri di sole cifre con un `+` facoltativo in testa.
- Salva su un file binario compatto e chiede conferma prima di uscire con modifiche non salvate.
- Si compila su Linux, macOS e Windows dallo stesso sorgente.

## Cosa si vede

Le schermate qui sotto sono state catturate dal programma vero in esecuzione in un terminale 80×25 e disegnate con la classica tavolozza VGA. Sul tuo computer le tonalità esatte dipendono dal tema di colori del terminale.

| | |
|---|---|
| ![Modulo nuovo contatto](docs/img/02-nuovo-contatto.png) **Nuovo contatto.** Un modulo a tre campi; Tab o le frecce passano da un campo all'altro, Invio sull'ultimo conferma. | ![Elenco contatti](docs/img/03-elenco.png) **Elenco contatti.** Sempre ordinato. Invio modifica il numero, Canc elimina, PagSu/PagGiù/Home/Fine scorrono. |
| ![Risultati della ricerca](docs/img/04-ricerca.png) **Cerca.** Scrivendo `ross` si trovano sia *Rossetti* sia *Rossi*: il testo viene cercato in qualunque punto, ignorando le maiuscole. | ![Modifica numero](docs/img/05-modifica.png) **Modifica numero.** Nome e cognome sono la chiave del contatto e sono in sola lettura; si cambia solo il numero. |
| ![Errore di validazione](docs/img/06-errore.png) **Controlli.** Gli errori compaiono in una finestra rossa; poi il modulo torna con i campi ancora compilati. | ![Conferma eliminazione](docs/img/07-elimina.png) **Elimina.** Chiede sempre conferma. |

L'asterisco rosso accanto al nome del file nella barra del titolo indica che ci sono modifiche non salvate. Uscendo in quello stato compare un'ultima domanda:

![Salvataggio all'uscita](docs/img/08-esci.png)

## Compilazione e uso

```sh
# Linux / macOS
gcc -std=c99 -Wall -Wextra -o rubrica rubrica.c     # oppure soltanto: make
./rubrica amici.rub

# Windows, MinGW
gcc -std=c99 -Wall -Wextra -o rubrica.exe rubrica.c
rubrica.exe amici.rub

# Windows, prompt dei comandi per sviluppatori di Visual Studio
cl /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS rubrica.c
rubrica.exe amici.rub
```

L'unico argomento è il file della rubrica. Se non esiste il programma parte con una rubrica vuota e crea il file al primo salvataggio.

### Tasti

| Tasto | Dove | Effetto |
|---|---|---|
| ↑ ↓, Home, Fine | menu, elenchi | spostano la selezione |
| 1–7 | menu | scelgono direttamente una voce |
| Invio | menu / elenco / modulo | seleziona / modifica il numero / campo successivo, conferma sull'ultimo |
| Tab | modulo | campo successivo |
| Canc | elenco | elimina il contatto selezionato |
| PagSu, PagGiù | elenchi | scorrono di una pagina |
| Esc, Ctrl+C | ovunque | torna indietro, annulla; dal menu, esce |

## Architettura

Tutto sta in [`rubrica.c`](rubrica.c), circa 1.200 righe divise in sei parti. Ogni parte chiama solo quelle sotto di lei e ogni funzione è definita prima del suo primo uso: il file non ha bisogno di prototipi e si legge dall'alto in basso.

![Architettura: un file, sei strati](docs/img/architettura.it.png)

| Parte | Righe | Responsabilità |
|---|---|---|
| 1 · La rubrica | 38–345 | I tipi `Contatto` e `Rubrica` e tutte le operazioni su di essi: aggiunta, modifica, eliminazione, ricerca, caricamento, salvataggio, validazione. Non legge dalla tastiera e non scrive sullo schermo; comunica l'esito con l'enum `Esito`, quindi si potrebbe riusare sotto un'interfaccia diversa. |
| 2 · Il terminale | 347–552 | L'unico codice che dipende dal sistema. Mette la console in modo grezzo, legge le dimensioni della finestra e traduce i tasti nei codici `TASTO_*`. Un'implementazione per POSIX (`termios`, `ioctl`) e una per Windows (API della console, `_getch`), scelte con `#ifdef _WIN32`. |
| 3 · Disegno | 554–688 | Posizionamento del cursore, colori, testo a larghezza fissa che tiene conto dell'UTF-8, finestre con cornice, titolo e ombra, lo sfondo a retino, la barra del titolo e la barra di stato. |
| 4 · Finestre di dialogo | 690–857 | Tre mattoni riutilizzabili: `messaggio`, `domanda` (sì / no / annulla) e `modulo` (campi di testo, alcuni dei quali possono essere in sola lettura). |
| 5 · Funzioni del menu | 859–1075 | Una funzione per ogni voce del menu. Ognuna raccoglie i dati con le finestre di dialogo, chiama la parte 1 e mostra il risultato. `sfoglia` è l'elenco scorrevole condiviso da elenco, ricerca, modifica ed eliminazione. |
| 6 · Menu e `main` | 1077–1228 | Controlla gli argomenti, carica il file, esegue il ciclo del menu e decide come uscire. |

### Scelte di progetto

**Un array dinamico ordinato.** I contatti stanno in un unico array contiguo di `Contatto` che raddoppia la capacità quando è pieno. È tenuto ordinato per (cognome, nome), confrontati senza distinguere le maiuscole, e quella coppia è anche la chiave univoca del contatto. `rubrica_posizione` è una ricerca binaria che restituisce la posizione del contatto oppure quella in cui andrebbe inserito: aggiunta, modifica ed eliminazione partono tutte dalla stessa ricerca O(log n); inserimento e rimozione spostano poi la coda con `memmove`. La ricerca per testo libero è una scansione lineare, perché deve guardare dentro ogni campo.

**Un file binario a record di lunghezza fissa.** Il file viene caricato per intero all'avvio e riscritto per intero a ogni salvataggio.

| Posizione | Byte | Contenuto |
|---|---|---|
| 0 | 4 | firma `RUBR` |
| 4 | 4 | versione del formato (`uint32_t`, oggi 1) |
| 8 | 4 | numero di contatti (`uint32_t`) |
| 12 | 84 × n | record: nome (32 byte), cognome (32), telefono (20), riempiti con zeri |

I record vengono azzerati prima di essere riempiti, così sul disco non finiscono byte casuali della memoria. In lettura non ci si fida del file: si controllano firma e versione, si forzano i terminatori delle stringhe e si riordina l'array.

**Un'interfaccia a caratteri ridisegnata a ogni tasto.** Non c'è un albero di controlli né una copia dello schermo in memoria. Ogni schermata è un ciclo che ridisegna tutto — sfondo, finestra, contenuto — e poi si ferma ad aspettare un tasto. Lo stato è fatto di poche variabili locali (la riga selezionata, il campo attivo). L'output è composto da semplici sequenze di escape ANSI scritte con `printf`; si usa lo schermo alternativo, così alla fine del programma riappare quello che c'era prima nel terminale, e `atexit` ripristina la console in qualunque modo si esca.

**Un nucleo portabile e uno strato sottile per il sistema.** Sopra la parte 2 il codice conosce solo `leggi_tasto()` e i codici `TASTO_*`. Sui sistemi POSIX un tasto speciale arriva come sequenza di escape, e un Esc da solo si distingue dall'inizio di una sequenza con un'attesa di un decimo di secondo; su Windows i tasti speciali arrivano da `_getch` come codici di due byte, e l'elaborazione delle sequenze ANSI viene attivata per usare lo stesso output.

### Limiti

- I campi di testo accettano solo ASCII stampabile: niente lettere accentate.
- Il file è scritto con l'ordine dei byte della macchina su cui gira il programma.
- Un contatto non si può rinominare: va eliminato e inserito di nuovo.
- Sviluppato e provato con GCC su Linux. Il codice per Windows è stato compilato ma non ancora provato su una vera console Windows.

## Contenuto del repository

```
rubrica.c        il programma completo
Makefile         make, make passi, make clean
passi/           passo1.c … passo9.c: il programma alla fine di ogni passo del tutorial
docs/img/        schermate e diagrammi usati in questa pagina
tools/cattura.py lo script che ha prodotto le schermate
```

### I nove passi

Ogni file in `passi/` si compila da solo; `passo9.c` è identico a `rubrica.c`. I passi 1 e 2 non vogliono il nome del file come argomento.

| Passo | Aggiunge |
|---|---|
| 1 | Terminale in modo grezzo e lettura dei tasti |
| 2 | Disegno: colori, cornici, finestre |
| 3 | Le strutture in memoria |
| 4 | Il menu principale |
| 5 | Il modulo per aggiungere un contatto |
| 6 | Elenco e ricerca |
| 7 | Il file binario |
| 8 | Modifica ed eliminazione |
| 9 | Array ordinato e ricerca binaria |

### Rigenerare le schermate

`tools/cattura.py` avvia il programma compilato in uno pseudo-terminale 80×25, gli invia i tasti e disegna quello che il terminale mostrerebbe. Serve Python 3 su Linux con `pyte` e `Pillow`:

```sh
make && python3 tools/cattura.py ./rubrica docs/img
```

## Autore

Gianluca Moroni — [gianjey.it](https://gianjey.it)

## Licenza

Distribuito con [licenza MIT](LICENSE).
