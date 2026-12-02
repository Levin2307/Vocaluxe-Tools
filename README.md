# Vocaluxe-Tools

Hilfsprogramm, das Vocaluxe vom USB-Stick startet und alles drumherum erledigt:

- **Mithören** der Mikrofone über die Lautsprecher (niedrige Latenz)
- **Song-Ordner** auf dem Stick finden und in Vocaluxe eintragen (Laufwerksbuchstabe wird automatisch angepasst)
- **Fehlende Laufzeitkomponenten** (Treiber) installieren
- **SingStar-Funkmikros** auf 2 Kanäle stellen

Ausführliche Anleitung: [Vocaluxe-Tools/ANLEITUNG.md](Vocaluxe-Tools/ANLEITUNG.md).

> **Hinweis:** Dies ist ein inoffizielles, privates Projekt. Es steht in keiner Verbindung zum Vocaluxe-Projekt, zu Sony
> (SingStar) oder zu Microsoft. „Vocaluxe“, „SingStar“ und „Microsoft“ sind Namen bzw. Marken der jeweiligen Inhaber und werden
> hier nur beschreibend verwendet. Vocaluxe selbst ist nicht Teil dieses Repos, ebenso wenig Lieder (Songs).
>
> Die `Vocaluxe-Tools.exe` ist nicht digital signiert und fordert für die Treiber-Installation Administratorrechte an.
> Windows SmartScreen oder Virenscanner können deshalb warnen. Wer der fertigen exe nicht traut, baut sie aus dem Quellcode selbst
> (`quellcode\build.bat`).

- `Vocaluxe-Tools/` – fertiges Programm (`Vocaluxe-Tools.exe`)
- `Vocaluxe-Tools/Treiber/` – Microsoft-Installer (nicht im Repo, wegen der Größe): `download-treiber.ps1` ausführen
- `quellcode/` – C++-Quellcode, bauen mit `build.bat` (Visual Studio 2019), Simulationstest mit `build.bat test`

## Die Reiter

### Start
![Start](docs/01-start.png)

Ein Klick auf **▶ Vocaluxe starten**. Darunter steht, ob alles bereit ist: Vocaluxe gefunden, Song-Ordner eingerichtet,
Laufzeitkomponenten vorhanden, SingStar-Empfänger erkannt, Mithören aktiv. Fehlt etwas, steht dort ein ✗ mit Hinweis auf den passenden Reiter.
Optional startet Vocaluxe sofort beim Öffnen der Tools, und beide schließen sich gemeinsam.

### Mithören
![Mithören](docs/02-mithoeren.png)

Legt den Gesang der Mikrofone mit etwa 20–30 ms Verzögerung auf die Lautsprecher. Jedes Mikro hat einen eigenen Lautstärkeregler
mit Pegelanzeige, dazu Gesamtlautstärke und Hall. Die Mikros werden automatisch gewählt (SingStar und die in Vocaluxe eingestellten).
Ein Pfeifschutz begrenzt Rückkopplung, und **Latenz messen** misst die echte Verzögerung vom Mikro bis zum Lautsprecher.

### USB-Stick & Songs
![USB-Stick & Songs](docs/03-usb-stick-songs.png)

Hier wählst du das Laufwerk des Sticks. Die Tools finden darauf Vocaluxe und alle Ordner „Songs“ und zeigen die Anzahl der Lieder.
Mit **Song-Pfad in Vocaluxe eintragen** wird der Ordner in die `Config.xml` auf dem Stick geschrieben. Da der Stick an jedem PC einen
anderen Laufwerksbuchstaben bekommt, wird der Pfad bei jedem Start automatisch angepasst. Ein Knopf kopiert Vocaluxe und die Tools
von diesem PC auf den Stick.

### Treiber
![Treiber](docs/04-treiber.png)

Prüft, welche Laufzeitkomponenten auf dem PC fehlen (Visual C++ 2010 und 2015–2022, DirectX-Runtime, .NET Framework 4.8),
und installiert sie mit **Alle fehlenden installieren**. Windows fragt dafür einmal nach Administratorrechten.
Die SingStar-Mikros brauchen keinen eigenen Treiber, GStreamer und FFmpeg bringt Vocaluxe selbst mit.

### Mikrofone dual
![Mikrofone dual](docs/05-mikrofone-dual.png)

Der SingStar-Funkempfänger liefert beide Mikros als Stereo-Signal (links = Mikro 1, rechts = Mikro 2). Steht das Gerät in Windows auf
1 Kanal, funktioniert nur ein Mikro. Hier kreuzt du das Gerät an und stellst es mit einem Klick auf 2 Kanäle um, auf Wunsch
zusammen mit dem Abschalten der Windows-Audioverbesserungen.

## Lizenz

MIT, siehe [LICENSE](LICENSE). Gilt für den Code in diesem Repo, nicht für Vocaluxe (GPL v3) und nicht für die Microsoft-Installer.
