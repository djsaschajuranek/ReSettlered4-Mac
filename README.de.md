<p align="center">
  <img src="assets/logo.png" alt="Logo von ReSettlered IV: ein goldenes R in Frakturschrift mit einer römischen IV" width="160">
</p>

<h1 align="center">ReSettlered IV für den Mac, mit neuem Spielinhalt und neuer Grafik</h1>

<p align="center">
  <b><em>Die Siedler IV Gold</em> (GOG-Version) als eigene App für Macs mit Apple-Chip.
  Du kannst das Dunkle Volk selbst spielen, die Computergegner sind schlauer, und zu zweit geht es übers Internet.
  Dazu Tag und Nacht, vier Jahreszeiten, Wetter und feinere Pixel.</b>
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
Wine und ohne Emulator läuft. Diese Fassung ändert, wie sich das Spiel spielt. Dazu kommen
die neue Grafik und ein einfacher Weg zur Mac-App. Getestet ist sie nur auf
dem Mac. Für Windows, Linux und Android nimm das Original.

## So sieht es aus

<table>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/summer.jpg" alt="Eine Römerstadt im Sommer"><br><sub>Eine Römerstadt im Sommer</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/winter.jpg" alt="Dieselbe Stadt im Winter"><br><sub>Dieselbe Stadt im Winter</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/night.jpg" alt="Nachts mit Fackeln und Feuern"><br><sub>Nachts mit Fackeln und Feuern</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/winter-night.jpg" alt="Winternacht"><br><sub>Winternacht</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/ruin.jpg" alt="Burgruine am Meer, einer der alten Orte"><br><sub>Burgruine am Meer, einer der alten Orte</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/dark-tribe.jpg" alt="Das Dunkle Volk, das du selbst spielen kannst"><br><sub>Das Dunkle Volk, das du selbst spielen kannst</sub></td>
  </tr>
</table>

Alles, was neu ist, steht unter [Was anders ist](#was-anders-ist-als-im-originalspiel).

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

### Spielen
- Du kannst das Dunkle Volk selbst spielen, allein oder zu zweit, mit den normalen
  Menüs des Spiels ([so geht es](#das-dunkle-volk-spielen)). Als Computergegner gibt
  es das Volk auch.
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
- Das Spiel speichert alle zehn Minuten von selbst.
- Träger holen Waren in einer sinnvolleren Reihenfolge.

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
- Jedes Volk startet in seiner eigenen Landschaft, mit eigenen Bäumen, Blumen und
  eigenem Boden.
- Alte Orte, auf jeder Karte andere: eine Burgruine auf der Klippe, Leuchttürme, ein
  Koloss, Säulen, Steinkreise.
- Leben am Strand: Riff, Wracks, Krabben, Schildkröten und Treibgut.
- Ab und zu eine Überraschung: ein Wal, Delfine, eine Füchsin mit Jungen, ein
  Sandsturm, eine Fata Morgana, Geister in der Wüste, Schneemänner, ein Dorffest am Abend.
- Spuren vom Krieg: dunkler Boden nach Kämpfen, Feuer, wo ein Haus verloren ging.

Fast jeden Teil kannst du im Hauptmenü unter **Einstellungen**, **Grafik**
abschalten. An den Spielregeln ändert die Grafik nichts. Zwei Spieler dürfen sie
verschieden einstellen.

### Das Dunkle Volk spielen
1. Wähle einen dunklen Gärtner aus und klicke mit rechts auf grünes Land. Er macht
   es dunkel.
2. Nimm im Hausmenü die Pilzfarm und setze sie auf dunkles Land. Sie kostet kein
   Baumaterial und bringt ihren Pilzfarmer mit.
3. Die Farmen bringen Mana. Auf der Seite Spezialisten bestellst du Gärtner,
   Schamanen, Schwertkämpfer, Bogenschützen und Pilzfarmer. Der Tempel macht sie
   aus Mana.
4. Schamanen verzaubern fremde Siedler. Deine Krieger zerstören gegnerische Türme.
5. Hast du Mana übrig, bau mehr: einen zweiten Tempel (60 Mana), eine Festung (100)
   oder eine Manakopterhalle (100). Sie wachsen Stück für Stück, solange Mana da ist.
   Bäume räumen sie selbst weg, sie brauchen aber viel dunkles Land.
6. Die Halle baut dir einen Manakopter. Klicke ihn mit links an und mit rechts dahin,
   wo er landen soll, auch über Wasser. Soldaten steigen ein, wenn du sie mit rechts
   auf ihn schickst. Am Ziel steigen alle aus.

Träger, Holz und Stein hat das Volk nicht. Fällt der letzte Tempel und steht auch keine
Festung mehr, hast du verloren.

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

Die Bilder oben zeigen die Grafik des Spiels. Sie gehört Ubisoft.

Das Projekt gehört nicht zu Ubisoft, Blue Byte oder GOG. Den größten Teil der
Änderungen in dieser Fassung hat eine KI geschrieben: Claude von Anthropic.
