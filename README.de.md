<p align="center">
  <img src="assets/logo.png" alt="Logo von ReSettlered IV: ein goldenes R in Frakturschrift mit einer römischen IV" width="160">
</p>

<h1 align="center">ReSettlered IV für den Mac, mit Grafik-Upgrade</h1>

<p align="center">
  <b><em>Die Siedler IV Gold</em> (GOG-Version) als eigene App für Macs mit Apple-Chip,
  mit Tag und Nacht, vier Jahreszeiten, Wetter und feineren Pixeln.</b>
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Deutsch</b>
</p>

> [!IMPORTANT]
> **Das Spiel ist nicht dabei.** Du brauchst deine eigene Kopie von *Die Siedler
> IV Gold* von GOG (`S4_Main.exe` 2.50.1516). Dein Mac baut die App selbst aus deiner Kopie.
> In der fertigen App steckt das Spiel: Gib sie nicht weiter.

Grundlage ist [ReSettlered IV](https://github.com/fthomys/ReSettlered4) von
fthomys. Es wandelt den Programmcode des alten Windows-Spiels so um, dass es ohne
Wine und ohne Emulator läuft. Diese Fassung bringt die neue Grafik mit, ein paar Funktionen
für zwei Spieler und einen einfachen Weg zur Mac-App. Getestet ist sie nur auf
dem Mac. Für Windows, Linux und Android nimm das Original.

## So bekommst du es zum Laufen

Du brauchst einen Mac mit Apple-Chip (M1 oder neuer), macOS 14 oder neuer
(getestet mit macOS 27), ungefähr 3 GB freien Platz und deine Kopie von GOG: den Offline-Installer
`setup_the_settlers_4_gold_2.50.1516_v2_(30536).exe` oder den Ordner eines
installierten Spiels.

Alle Befehle kommen in das Programm **Terminal**.

1. Apples Entwicklerwerkzeuge installieren. Es öffnet sich ein Fenster: Klick auf
   **Installieren** und warte, bis alles fertig ist. Sagt das Terminal, dass sie
   schon da sind, mach mit Schritt 2 weiter.

   ```
   xcode-select --install
   ```

2. [Homebrew](https://brew.sh/de) installieren, falls es noch fehlt. Führe auch die
   Befehle aus, die es am Ende unter „Next steps“ anzeigt. Danach:

   ```
   brew install sdl3 pkgconf
   ```

3. Dieses Projekt holen. Im Pfad des Ordners darf kein Leerzeichen stehen:

   ```
   git clone https://github.com/djsaschajuranek/ReSettlered4-Mac.git
   cd ReSettlered4-Mac
   ```

4. Die App bauen. Tippe `tools/mac-app.sh` und ein Leerzeichen, zieh den Installer
   (oder den Spielordner) ins Terminal-Fenster und drück Enter. Tippst du den Pfad
   selbst, setz ihn in Anführungszeichen:

   ```
   tools/mac-app.sh "/Pfad/zu/setup_the_settlers_4_gold_2.50.1516_v2_(30536).exe"
   ```

   Auf einem M4 Pro hat das 40 Sekunden gedauert, andere Macs brauchen länger.
   Am Ende steht `Done`.
5. `ReSettlered4.app` liegt jetzt im Projektordner, `open .` zeigt ihn im Finder. Zieh
   die App in den Ordner „Programme“ und öffne sie. Startet das Spiel auf
   Englisch, stell im Hauptmenü unter **Settings**, **General** Deutsch ein. Es gilt ab dem
   nächsten Start.

Gibt es eine neue Fassung: `cd ReSettlered4-Mac`, dann `git pull`, danach Schritt 4
und 5 noch einmal. Ersetze dabei die alte App. Es wird nur neu gebaut, was sich geändert hat.

### Wenn es nicht klappt

| Was du siehst | Was du tust |
|---|---|
| `No Exe/S4_Main.exe in ...` | Das ist nicht der Spielordner. Darin muss `Exe/S4_Main.exe` liegen. |
| `... is not the file ... describes` | Deine Kopie ist eine andere Version. Nur GOG 2.50.1516 geht. |
| `make cannot work in a path with spaces` | Leg den Projektordner woanders hin, zum Beispiel in deinen Benutzerordner. |
| `It did not compile` | Der Grund steht am Ende von `build-mac/build.log`. |
| Das Spiel ist langsam | Schalte im Hauptmenü unter **Einstellungen**, **Grafik** zuerst **Feinere Pixel** aus. |

Spielstände, Einstellungen und das Protokoll liegen in
`~/Library/Application Support/ReSettlered4/`. Klick im Finder auf **Gehe zu**, **Gehe
zum Ordner …** und füg diesen Pfad ein. Ein neuer Bau ändert daran nichts.

## Was anders ist als im Originalspiel

### Grafik
- Karte, Häuser, Figuren und Menüs haben feinere Pixel. Ein kleines neuronales
  Netz zeichnet sie auf deinem Mac aus deiner eigenen Kopie.
- Tag und Nacht, mit hellen Fenstern, Laternen, Schmieden und Fackeln.
- Vier Jahreszeiten. Im Winter liegt Schnee auf Dächern, Bäumen, Boden und Bergen, und
  die Siedler hinterlassen Fußspuren.
- Regen, Gewitter, Schnee, Nebel und Wolkenschatten, dazu die passenden
  Geräusche.
- Bäume und Gras im Wind, Wellen mit Schaum, Vögel und Schmetterlinge.
- Hühner, Katzen, Hunde, Kinder und Wäsche an den Häusern, ausgetretene Wege.
- Neuer Hausbau: Gerüst, Mauern, Dachstuhl, Ziegel.

Fast jeden Teil kannst du im Hauptmenü unter **Einstellungen**, **Grafik**
abschalten. An den Spielregeln ändert die Grafik nichts. Zwei Spieler dürfen sie
verschieden einstellen.

### Spielen
- Zu zweit übers Internet ohne Server: Ihr schickt euch gegenseitig einen Code,
  zum Beispiel über WhatsApp. Sprechen könnt ihr auch, solange ihr die Taste **-**
  haltet.
- Einen Spielstand zu zweit könnt ihr mit einer Einladung fortsetzen.
- Krieg und Frieden: Frieden anbieten oder Krieg erklären, auch bei
  Computergegnern.
- Computergegner greifen nur Türme an, die sie gefunden haben. Vor einem Angriff
  schicken sie Späher und schätzen deine Armee nach dem, was die gesehen haben.
- Sie nehmen lieber Türme in der Nähe, gehen heim, wenn der nächste zu stark
  ist, und sind verschieden geduldig.
- Springen viele Fische im Wasser, lohnt sich dort eine Fischerhütte. Siehst du
  keine, gibt es wenig zu fangen.
- Das Dunkle Volk als Computergegner, auch zu zweit. Oder du spielst es selbst: Du
  führst die Armee, der Computer kümmert sich um Farmen und neue Krieger.
- Das Spiel speichert alle zehn Minuten von selbst.
- Träger holen Waren in einer sinnvolleren Reihenfolge.

### Grenzen
- Zu zweit braucht ihr auf beiden Macs denselben Stand dieser Fassung.
- Die Verbindung geht direkt von Mac zu Mac. Manche Netze lassen das nicht zu,
  vor allem im Mobilfunk.
- Mit der ganzen Grafik braucht das Spiel ungefähr 2,5 GB Arbeitsspeicher.
- Die Kampagnen hat noch niemand bis zum Ende durchgespielt.

## Fehler melden

[Schreib ein Issue](https://github.com/djsaschajuranek/ReSettlered4-Mac/issues/new)
und häng `resettlered4.log` an ([wo es liegt](#wenn-es-nicht-klappt)). Fehler dieser Fassung bitte nicht beim
Originalprojekt melden. Spieldateien, der Ordner `gen/` und die fertige App
gehören nie in eine Meldung.

## Lizenz und Dank

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Grundlage ist
[ReSettlered IV](https://github.com/fthomys/ReSettlered4) von fthomys. Fremde
Bausteine stehen in [CREDITS.md](CREDITS.md), Rechtliches in
[LEGAL.md](LEGAL.md), der Datenschutz in [PRIVACY.md](PRIVACY.md).

Das Projekt gehört nicht zu Ubisoft, Blue Byte oder GOG. Den größten Teil der
Änderungen in dieser Fassung hat eine KI geschrieben: Claude von Anthropic.
