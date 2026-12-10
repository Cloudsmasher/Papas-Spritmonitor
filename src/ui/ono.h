// Parser für die mobile Preisliste von Tank ONO (m.tank-ono.cz, page=cenik).
// Aufbau laut Abruf vom 10.12.2026:
//   <div class="divprgw">NATURAL 95\n</div>
//   <div class="divprice"> 36<sup>50</sup> </div>      → 36,50 CZK
//   <div class="divpriceeu"> 1<sup>502</sup></div>     → 1,502 €
#pragma once

namespace ono {
// Sucht den Kraftstoff exakt nach Namen (z. B. "NATURAL 95", nicht "NATURAL 95+")
// und liest den EUR-Preis der Seite. false, wenn nicht gefunden oder unplausibel (nicht 1,00–3,00 €).
bool parseEur(const char *html, const char *fuelName, float &eur);
}  // namespace ono
