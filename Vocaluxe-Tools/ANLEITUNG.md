# Vocaluxe-Tools – Vocaluxe vom USB-Stick, ohne Gefummel

`Vocaluxe-Tools.exe` startet Vocaluxe und kümmert sich um alles drumherum:

| Reiter | Was er macht |
|---|---|
| **Start** | Ein Klick auf **▶ Vocaluxe starten**. Darunter siehst du, ob alles bereit ist: Vocaluxe, Songs, Treiber, Mikrofone und Mithören. |
| **Mithören** | Der Gesang aus den Mikros kommt mit sehr geringer Verzögerung (ca. 20–30 ms) über die Lautsprecher. Mit Lautstärke pro Sänger, Hall, Pfeifschutz und Latenzmessung. |
| **USB-Stick & Songs** | Du wählst den Stick, die Tools suchen dort Vocaluxe und die Ordner „Songs“ und tragen den Pfad in die Vocaluxe-Konfiguration ein. |
| **Treiber** | Installiert alles, was Vocaluxe auf einem frischen PC fehlt. Die Installer liegen im Ordner `Treiber`, ein Download ist nicht nötig. |
| **Mikrofone dual** | Stellt den SingStar-Empfänger auf 2 Kanäle, damit beide Mikros funktionieren. |

## Den Stick einmalig einrichten

So soll der Stick am Ende aussehen:

```
USB-Stick
├── Vocaluxe\            (Vocaluxe mit Config.xml, …)
│   └── Songs\           (deine Lieder, oder ein Songs-Ordner woanders auf dem Stick)
└── Vocaluxe-Tools\
    ├── Vocaluxe-Tools.exe
    └── Treiber\         (Installer von Microsoft, ca. 250 MB)
```

1. Starte `Vocaluxe-Tools.exe`, entweder vom PC oder schon vom Stick.
2. Wähle im Reiter **USB-Stick & Songs** den Stick aus.
3. Ist dort noch kein Vocaluxe, klicke **„Vocaluxe + Tools von diesem PC auf den Stick kopieren“**.
   Dein Vocaluxe von diesem PC und die Tools landen dann auf dem Stick.
4. Hake die gefundenen Song-Ordner an und klicke **„Song-Pfad in Vocaluxe eintragen“**.
5. Starte ab jetzt immer `Vocaluxe-Tools.exe` **vom Stick**. Tipp: Setze im Reiter **Start** den Haken
   „Vocaluxe sofort starten …“. Dann genügt ein Doppelklick, und die Tools schließen sich mit Vocaluxe.

## An einem fremden PC

1. Stick einstecken und `Vocaluxe-Tools\Vocaluxe-Tools.exe` starten.
2. Fehlen Komponenten, öffnet sich der Reiter **Treiber** von selbst. Klicke **„Alle fehlenden installieren“**
   und bestätige einmal die Windows-Abfrage nach Administratorrechten. Das .NET Framework kann bis zu 10 Minuten dauern.
3. Bei Funk-Mikros: Öffne den Reiter **Mikrofone dual** und klicke **„Auf 2 Kanäle umstellen“**.
   Das ist nur nötig, wenn dort „1 Kanal“ steht.
4. Klicke **▶ Vocaluxe starten**.

Der Stick hat auf jedem PC einen anderen Laufwerksbuchstaben. Die Tools tragen den richtigen Song-Pfad
bei jedem Start automatisch ein.

## Was im Ordner „Treiber“ steckt und warum

| Datei | Wofür |
|---|---|
| `vcredist2010_x64.exe` | Visual C++ 2010. Braucht SlimDX, also die Direct3D-Grafik von Vocaluxe. |
| `vc_redist2015-2022_x64.exe` | Visual C++ 2015–2022. Für die Video-Wiedergabe und die Tonhöhenerkennung. |
| `directx_Jun2010_redist.exe` | DirectX-Endbenutzer-Runtime (d3dx9/10/11_43, XInput 1.3, X3DAudio 1.7). **Fehlt in Windows 10/11.** |
| `ndp48-x86-x64-allos-enu.exe` | .NET Framework 4.8. Vocaluxe braucht mindestens 4.7.1, das in Windows 10 ab Version 1803 schon vorhanden ist. |

Nicht nötig sind:
- **Treiber für SingStar-Mikros:** Die nutzen den Windows-Standardtreiber.
- **GStreamer, FFmpeg, PortAudio:** Die bringt Vocaluxe im Ordner `libs` selbst mit.

Alle Installer stammen direkt von Microsoft und sind digital signiert. Die Tools prüfen vor der Installation,
was schon vorhanden ist, und installieren nur, was fehlt.

## Gut zu wissen

- **Verzögerung beim Mithören:** Am besten sind Lautsprecher am PC-Ausgang oder per USB. Beim Fernseher per HDMI
  den **Spiel-Modus** einschalten. Bluetooth ist für Gesang zu langsam (150–300 ms).
- **Rückkopplung:** Lautsprecher sollten nicht direkt auf die Mikros zeigen. Bei Rückkopplung senkt der Pfeifschutz kurz die Lautstärke.
- **Reparatur:** Die Tools entfernen den fehlerhaften Abschnitt `<SongFolders>` aus `Vocaluxe.exe.config`.
  Er ließ Vocaluxe abstürzen. Vorher wird eine Sicherung `.bak` angelegt, ebenso von `Config.xml`.
- **Einstellungen:** Sie stehen in `Vocaluxe-Tools.ini` neben der exe und reisen mit dem Stick.
