# Vocaluxe-Tools

Hilfsprogramm, das Vocaluxe vom USB-Stick startet und alles drumherum erledigt: Mithören der Mikrofone über die
Lautsprecher (niedrige Latenz), Song-Ordner auf dem Stick eintragen, fehlende Laufzeitkomponenten installieren,
SingStar-Funkmikros auf 2 Kanäle stellen. Details: [Vocaluxe-Tools/ANLEITUNG.md](Vocaluxe-Tools/ANLEITUNG.md).

- `Vocaluxe-Tools/` – fertiges Programm (`Vocaluxe-Tools.exe`)
- `Vocaluxe-Tools/Treiber/` – Microsoft-Installer (nicht im Repo, wegen der Größe): `download-treiber.ps1` ausführen
- `quellcode/` – C++-Quellcode, bauen mit `build.bat` (Visual Studio 2019), Simulationstest mit `build.bat test`
