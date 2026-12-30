#!/usr/bin/env python3
"""Guida il programma vero in uno pseudo-terminale 80x25 e salva le schermate
come PNG. Uso: cattura.py <eseguibile> <cartella immagini>"""
import os, pty, select, struct, sys, time, fcntl, termios
import pyte
from PIL import Image, ImageDraw, ImageFont

RIGHE, COLONNE = 25, 80
VGA = {
    "black": (0, 0, 0), "red": (170, 0, 0), "green": (0, 170, 0),
    "brown": (170, 85, 0), "blue": (0, 0, 170), "magenta": (170, 0, 170),
    "cyan": (0, 170, 170), "white": (170, 170, 170),
    "brightblack": (85, 85, 85), "brightred": (255, 85, 85),
    "brightgreen": (85, 255, 85), "brightbrown": (255, 255, 85),
    "brightyellow": (255, 255, 85), "brightblue": (85, 85, 255),
    "brightmagenta": (255, 85, 255), "brightcyan": (85, 255, 255),
    "brightwhite": (255, 255, 255),
}
FONT = ImageFont.truetype(
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 20)
CW = int(round(FONT.getlength("M")))
ASC, DESC = FONT.getmetrics()
CH = ASC + DESC
BORDO = 14


def colore(nome, predefinito):
    if nome == "default":
        return predefinito
    if nome in VGA:
        return VGA[nome]
    return tuple(int(nome[i:i + 2], 16) for i in (0, 2, 4))


def disegna(schermo, percorso):
    img = Image.new("RGB", (COLONNE * CW + 2 * BORDO, RIGHE * CH + 2 * BORDO),
                    (24, 24, 24))
    d = ImageDraw.Draw(img)
    for y in range(RIGHE):
        riga = schermo.buffer[y]
        for x in range(COLONNE):
            c = riga[x]
            fg = colore(c.fg, VGA["white"])
            bg = colore(c.bg, VGA["black"])
            if c.reverse:
                fg, bg = bg, fg
            x0, y0 = BORDO + x * CW, BORDO + y * CH
            d.rectangle([x0, y0, x0 + CW - 1, y0 + CH - 1], fill=bg)
            ch = c.data
            if ch == "\u2591":  # retino: disegnato a mano, uniforme
                for py in range(0, CH, 2):
                    for px in range((py // 2) % 2 * 2, CW, 4):
                        d.point((x0 + px, y0 + py), fill=fg)
            elif ch.strip():
                d.text((x0, y0), ch, font=FONT, fill=fg)
    if not schermo.cursor.hidden:
        x0 = BORDO + schermo.cursor.x * CW
        y0 = BORDO + schermo.cursor.y * CH
        d.rectangle([x0, y0 + CH - 4, x0 + CW - 1, y0 + CH - 2],
                    fill=VGA["brightwhite"])
    img.save(percorso, optimize=True)


class Sessione:
    def __init__(self, argv):
        self.schermo = pyte.Screen(COLONNE, RIGHE)
        self.flusso = pyte.ByteStream(self.schermo)
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ["TERM"] = "xterm-256color"
            os.execv(argv[0], argv)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ,
                    struct.pack("HHHH", RIGHE, COLONNE, 0, 0))
        self.leggi()

    def leggi(self, quiete=0.4):
        while True:
            pronto, _, _ = select.select([self.fd], [], [], quiete)
            if not pronto:
                return
            try:
                dati = os.read(self.fd, 65536)
            except OSError:
                return
            if not dati:
                return
            self.flusso.feed(dati)

    def tasti(self, *sequenze):
        for s in sequenze:
            os.write(self.fd, s.encode())
            time.sleep(0.25)  # piu' del decimo di secondo atteso dopo ESC
            self.leggi()

    def testo(self):
        return "\n".join(self.schermo.display)

    def scatta(self, cartella, nome):
        disegna(self.schermo, os.path.join(cartella, nome + ".png"))


SU, GIU, INVIO, ESC, TAB, CANC = "\x1b[A", "\x1b[B", "\r", "\x1b", "\t", "\x1b[3~"

CONTATTI = [
    ("Mario", "Rossi", "3331234567"),
    ("Laura", "Bianchi", "+39021234567"),
    ("Anna", "Ferrari", "3479876543"),
    ("Luca", "Colombo", "0296701234"),
    ("Marta", "Esposito", "3385551234"),
    ("Paolo", "Ricci", "+393401112233"),
    ("Chiara", "Galli", "3204445566"),
    ("Sara", "Rossetti", "3358889900"),
]


def main():
    eseguibile, cartella = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    os.makedirs(cartella, exist_ok=True)
    archivio = os.path.join(cartella, "amici.rub")
    if os.path.exists(archivio):
        os.remove(archivio)
    os.chdir(cartella)
    s = Sessione([eseguibile, "amici.rub"])

    # Inserisce tutti i contatti tranne l'ultimo.
    for nome, cognome, tel in CONTATTI[:-1]:
        s.tasti("1", nome, TAB, cognome, TAB, tel, INVIO, " ")
    s.tasti("6", " ")                      # salva
    s.scatta(cartella, "01-menu")

    nome, cognome, tel = CONTATTI[-1]      # modulo compilato
    s.tasti("1", nome, TAB, cognome, TAB, tel)
    s.scatta(cartella, "02-nuovo-contatto")
    s.tasti(INVIO, " ")

    s.tasti("2", GIU, GIU)                 # elenco ordinato
    s.scatta(cartella, "03-elenco")
    s.tasti(ESC)

    s.tasti("3", "ross", INVIO)            # ricerca
    s.scatta(cartella, "04-ricerca")
    s.tasti(INVIO)                         # modifica del numero
    s.scatta(cartella, "05-modifica")
    s.tasti(ESC, ESC)

    s.tasti("1", "Mario", TAB, "Rossi", TAB, "33-12ab", INVIO)  # errore
    s.scatta(cartella, "06-errore")
    s.tasti(" ", ESC)

    s.tasti("5", GIU, INVIO)               # conferma eliminazione
    s.scatta(cartella, "07-elimina")
    s.tasti("n", ESC)

    s.tasti("7")                           # uscita con modifiche da salvare
    s.scatta(cartella, "08-esci")
    s.tasti("s")
    _, stato = os.waitpid(s.pid, 0)
    print("uscita:", os.WEXITSTATUS(stato),
          "- file:", os.path.getsize("amici.rub"), "byte")


if __name__ == "__main__":
    main()
