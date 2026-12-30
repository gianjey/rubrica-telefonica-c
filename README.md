# Rubrica telefonica in C

**English** · [Italiano](README.it.md)

A phone book for the terminal with a DOS-style character interface — menus, framed windows with shadows, arrow keys — written in a single C99 file with no libraries beyond the standard one and the operating system's console API.

![Main menu](docs/img/01-menu.png)

The program is the result of an Italian step-by-step tutorial, *Rubrica telefonica in C passo passo*: the [`passi/`](passi) folder holds the complete program as it stands at the end of each of the nine steps.

> The interface is in Italian. *Rubrica* means phone book; the menu reads Add contact, Contact list, Search, Edit number, Delete contact, Save, Exit.

## What it does

- Adds, lists, searches, edits and deletes contacts (first name, last name, phone number).
- Keeps contacts sorted by last name, then first name, ignoring case.
- Searches for a piece of text inside first name, last name or number.
- Validates input: mandatory names, numbers made of digits with an optional leading `+`.
- Saves to a compact binary file and asks before exiting with unsaved changes.
- Builds on Linux, macOS and Windows from the same source file.

## What you will see

All screens below were captured from the real program running in an 80×25 terminal and drawn with the classic VGA palette. On your machine the exact shades depend on your terminal's colour theme.

| | |
|---|---|
| ![New contact form](docs/img/02-nuovo-contatto.png) **New contact.** A form with three fields; Tab or the arrows move between them, Enter on the last one confirms. | ![Contact list](docs/img/03-elenco.png) **Contact list.** Always sorted. Enter edits the number, Del deletes, PgUp/PgDn/Home/End scroll. |
| ![Search results](docs/img/04-ricerca.png) **Search.** Typing `ross` finds both *Rossetti* and *Rossi*: the text is looked for anywhere, case-insensitively. | ![Edit number](docs/img/05-modifica.png) **Edit number.** The name is the key of the contact and is read-only; only the number can change. |
| ![Validation error](docs/img/06-errore.png) **Validation.** Errors appear in a red box; afterwards the form comes back with the fields still filled in. | ![Delete confirmation](docs/img/07-elimina.png) **Delete.** Always asks for confirmation. |

The red asterisk next to the file name in the title bar means there are unsaved changes. Leaving the program in that state brings up one last question:

![Save on exit](docs/img/08-esci.png)

## Build and run

```sh
# Linux / macOS
gcc -std=c99 -Wall -Wextra -o rubrica rubrica.c     # or simply: make
./rubrica amici.rub

# Windows, MinGW
gcc -std=c99 -Wall -Wextra -o rubrica.exe rubrica.c
rubrica.exe amici.rub

# Windows, Visual Studio developer prompt
cl /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS rubrica.c
rubrica.exe amici.rub
```

The only argument is the phone book file. If it does not exist the program starts with an empty phone book and creates the file on the first save.

### Keys

| Key | Where | Effect |
|---|---|---|
| ↑ ↓, Home, End | menu, lists | move the selection |
| 1–7 | menu | pick an entry directly |
| Enter | menu / list / form | select / edit number / next field, confirm on the last one |
| Tab | form | next field |
| Del | list | delete the selected contact |
| PgUp, PgDn | lists | scroll one page |
| Esc, Ctrl+C | everywhere | go back, cancel; from the menu, exit |

## Architecture

Everything lives in [`rubrica.c`](rubrica.c), about 1,200 lines split into six parts. Each part only calls the parts below it, and every function is defined before its first use, so the file needs no forward declarations and reads top to bottom.

![Architecture: one file, six layers](docs/img/architettura.en.png)

| Part | Lines | Responsibility |
|---|---|---|
| 1 · The phone book | 38–345 | The `Contatto` and `Rubrica` types and every operation on them: add, edit, delete, search, load, save, validation. It performs no input and no output on the screen and reports results through the `Esito` enum, so it could be reused under a different interface. |
| 2 · Terminal | 347–552 | The only platform-dependent code. Switches the console to raw mode, reads the window size and turns key presses into `TASTO_*` codes. One implementation for POSIX (`termios`, `ioctl`), one for Windows (console API, `_getch`), selected with `#ifdef _WIN32`. |
| 3 · Drawing | 554–688 | Cursor positioning, colours, UTF-8-aware fixed-width text, framed windows with a title and a shadow, the desktop background, title bar and status bar. |
| 4 · Dialogs | 690–857 | Three reusable building blocks: `messaggio` (message box), `domanda` (yes / no / cancel) and `modulo` (a form made of text fields, some of which can be read-only). |
| 5 · Menu actions | 859–1075 | One function per menu entry. Each one collects input through the dialogs, calls part 1 and shows the outcome. `sfoglia` is the scrolling list shared by list, search, edit and delete. |
| 6 · Menu and `main` | 1077–1228 | Checks the arguments, loads the file, runs the menu loop and decides how to exit. |

### Design choices

**A sorted dynamic array.** Contacts sit in one contiguous `Contatto` array that doubles its capacity when full. It is kept sorted by (last name, first name), compared case-insensitively, and that pair is also the unique key of a contact. `rubrica_posizione` is a binary search that returns either the position of the contact or the position where it should be inserted, so add, edit and delete all start with the same O(log n) lookup; inserting and removing then shift the tail with `memmove`. The free-text search is a linear scan, because it has to look inside every field.

**A binary file with fixed-size records.** The file is loaded entirely at startup and rewritten entirely on save.

| Offset | Size | Content |
|---|---|---|
| 0 | 4 | signature `RUBR` |
| 4 | 4 | format version (`uint32_t`, currently 1) |
| 8 | 4 | number of contacts (`uint32_t`) |
| 12 | 84 × n | records: first name (32 bytes), last name (32), phone (20), NUL-padded |

Records are zeroed before being filled, so no stray memory ends up on disk. On load nothing in the file is trusted: signature and version are checked, string terminators are forced and the array is sorted again.

**An immediate-mode text interface.** There is no widget tree and no screen buffer. Every screen is a loop that redraws everything — background, window, contents — and then blocks waiting for one key. State is a handful of local variables (the selected row, the active field). Output is plain ANSI escape sequences written with `printf`; the alternate screen buffer is used so that the terminal's previous contents come back when the program ends, and `atexit` restores the console mode on every exit path.

**One portable core, one thin platform layer.** Above part 2 the code only knows `leggi_tasto()` and the `TASTO_*` codes. On POSIX systems a special key arrives as an escape sequence, and a lone Esc is told apart from the start of a sequence with a tenth-of-a-second timeout; on Windows special keys arrive as two-byte codes from `_getch`, and virtual terminal processing is enabled so the same ANSI sequences work for output.

### Limits

- Text fields accept printable ASCII only: no accented letters.
- The file is written in the byte order of the machine that runs the program.
- A contact cannot be renamed: delete it and add it again.
- Developed and tested with GCC on Linux. The Windows code has been compiled but not yet tried on a real Windows console.

## Repository layout

```
rubrica.c        the complete program
Makefile         make, make passi, make clean
passi/           passo1.c … passo9.c: the program at the end of each tutorial step
docs/img/        screenshots and diagrams used in this page
tools/cattura.py the script that produced the screenshots
```

### The nine steps

Each file in `passi/` compiles on its own; `passo9.c` is identical to `rubrica.c`. Steps 1 and 2 take no file argument.

| Step | Adds |
|---|---|
| 1 | Raw terminal mode and key reading |
| 2 | Drawing: colours, frames, windows |
| 3 | The in-memory structures |
| 4 | The main menu |
| 5 | The form for adding a contact |
| 6 | Contact list and search |
| 7 | The binary file |
| 8 | Edit and delete |
| 9 | Sorted array and binary search |

### Regenerating the screenshots

`tools/cattura.py` starts the compiled program in an 80×25 pseudo-terminal, sends it key presses and renders what the terminal would show. It needs Python 3 on Linux with `pyte` and `Pillow`:

```sh
make && python3 tools/cattura.py ./rubrica docs/img
```

## Author

Gianluca Moroni — [gianjey.it](https://gianjey.it)

## License

Released under the [MIT License](LICENSE).
