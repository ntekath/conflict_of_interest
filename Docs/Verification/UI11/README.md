# UI11 – Nachweise

01.12.2026. `Regression.txt`: 32/32 relevante Tests (sämtliche UI-, Investment-, AP09.5b/c- und MAP05-Abnahmen). `FinalUITests.txt`: sämtliche 19 UI-Prüfungen mit endgültiger Navigation erfolgreich. `FinalHistoryTests.txt`: die drei UI11-Tests mit zusätzlichen Detail-/Karten-Zurückassertionen erneut erfolgreich. Kein neuer vollständiger Wirtschafts-Gesamtlauf; der Wirtschaftskern bleibt unverändert.

Editor, Game und Shipping regulär gebaut; Ausgaben in `*Build.txt`. Die vorhandenen Fremdplattform-SDK-Hinweise beim Start betreffen keine fehlgeschlagenen Windows-Builds. `UIRefresh.txt` hält die bestehende getrennte HUD-Messung fest. Der UI11-Widgettest prüft zusätzlich stabile Zeilenidentität über echte Snapshotänderungen, getrennt vom ausdrücklichen Neuordnen/Filterwechsel.

Native Sicht-/Klickprüfung auf zwei Auflösungen:

- `UI11_720_list.png`: einklappbare kompakte Liste über der Karte, reale vier eigene Lieferregeln, Karte bleibt nutzbar. Lange Karten sind vertikal scrollbar.
- `UI11_720_blocked_detail.png`: Klick auf blockierte Nahrungslieferregel Rostock → Rotterdam öffnet vollständige Ursache „passendes Fahrzeug am Quellhub fehlt/ist gebunden“, weist auf die bestehende Lieferregel, markiert Rostock und verändert keine Buchung.
- `UI11_1080_build.png`: echter Fabrikbau aus vorhandenem Spieler-Guthaben (6.000 USD / 48 Stunden), bei Stunde 12 noch im Bau, Zeitplan 25 %, Fertigstellung 03.01.1913 00:00. Filter Bau/Ausbau; linke Stadtansicht bleibt erhalten.
- `UI11_1080_build_detail.png`: lesendes Baudetail, derselbe gebundene Betrag/Fortschritt/Termin, Region Rotterdam markiert. Bestehende Bau-/Standortansicht erreichbar.

Die vorherige native 720p-Prüfung bestätigte denselben Fabrikbau zusätzlich bei 12,5 % und erfolgreichen Detailklick. Nach Kürzung der Kartentexte wurden die oben abgelegten endgültigen Aufnahmen neu geprüft. Fensterrahmen bei 720p ist Teil der Aufnahme (1282×752), Client 1280×720. 1080p ist echtes 1920×1080-Vollbild.

Keine Spielstände gespeichert/gelöscht, keine Waren/Geldzugaben, keine neue Ereignisqueue. Saveformat bleibt 15. Die sechs Spielstunden Abschlussanzeige und ihre exakte Grenze werden aus existierenden Abschlussdaten geprüft; das Laden rekonstruiert dieselbe Liste ohne neue Ereignisse.
