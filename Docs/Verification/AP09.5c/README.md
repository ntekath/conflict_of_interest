# Nachweise AP09.5c

Stand 01.12.2026. Nur vorhandene kostenlose lokale Werkzeuge/Daten.

- `Targeted.txt`: fünf Markt-Abnahmen mit stabiler ID/Preis/Zeit, Teilausführung, Storno, exaktem Ablauf, Verderb, Aufschlag-Erneuerung, Budgetfenster und deterministischer Save-Fortsetzung.
- `FullTests.txt`: vollständige Regression; `FinalTargeted.txt`: anschließende Prüfungen nach der ergänzten eigenen Auftragsanzeige.
- `EditorBuild.txt`, `GameBuild.txt`, `ShippingBuild.txt`: reguläre Builds, ohne Modul-Suffix oder Live-Coding-Umgehung.
- `UIRefresh.txt`: getrennte Messung der HUD-Aktualisierung bei 240 unveränderten Frames. UI12 bleibt ein eigener Auftrag.
- `Normal35Days.csv`: unveränderte normale Europa-Steuerpartie; echte monatliche Bemessung/Zahlung, endliche Staatsreserve, keine neuen Zuschüsse. `Retail30Days.csv`: tatsächliche Ladenversorgung, Konsum und Zahlungen mit Save-Replay.

Native Sichtprüfung: `AP095c_720_validity.png` zeigt bei Stunde 19 noch 5 Stunden Restgültigkeit derselben Offerte; `AP095c_720_plan.png` die festen Preis-/Ortsbedingungen; `AP095c_720_expired.png` die erklärte, nicht mehr offene Auswahl mit Rückweg zu aktuellen Angeboten. `AP095c_1080_validity.png` und `AP095c_1080_plan.png` zeigen dieselben Bedingungen bei 1080p (Stunde 12, 12 Stunden Restlaufzeit). Keine Testpartie gespeichert und kein vorhandener Spielstand gelöscht.

Baseline: `../AP09.5b/MarketBefore.txt` (Sequenz 7 → 29; erste Offerte bereits ersetzt). Gleicher AP09.5c-Messfall: Sequenz 7 → 8, dieselbe erste Offerte noch offen. Einzelne Mikrosekundenmessungen sind lokale Debugmesspunkte, kein allgemeines Performanceversprechen.

Händlerregression: Prüfzeitraum 96 Stunden, da die erste echte städteübergreifende Fremdfracht nun planmäßig in Stunde 73 ankommt. Keine verkürzte Fahrtdauer oder zusätzliche Ware. Spekulative offene Käufe/laufende Warenfracht werden von regulärer Ladenbeschaffung und Leerfahrten getrennt. Nach verworfener Transportbuchung werden Kontoverweise neu bezogen.

Aktuelles Saveformat 15; keine Migration alter Partien.

Gesamtlauf: 119/120 erfolgreich, ein UI09-Test mit inzwischen belegtem Fahrzeug. Danach ausschließlich UI-Anzeigetexte und diese Testannahme angepasst; 15/15 abschließende relevante Prüfungen erfolgreich. `FinalCoverage.txt` weist alle 120 verschiedenen Tests erfolgreich nach, über diese beiden Läufe kombiniert. Kein zweiter kompletter Lauf behauptet.
