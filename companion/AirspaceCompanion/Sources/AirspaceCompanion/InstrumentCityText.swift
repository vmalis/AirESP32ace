// AirESP32ace
// Created by VM, November 2026

import Foundation

extension Airport {
    /// The Mac UI keeps the full Unicode name. The instrument's tiny font
    /// includes every city spelling in the bundled catalog; prefer a known
    /// displayable spelling before transliterating an unbundled script.
    var instrumentCity: String {
        InstrumentCityText.label(displayCity, catalog: { AirportCityCatalog.city(for: self) })
    }
}

enum InstrumentCityText {
    static func label(_ city: String, catalog: () -> String? = { nil }) -> String {
        func normalized(_ text: String) -> String {
            text.precomposedStringWithCanonicalMapping
                .split(whereSeparator: { $0.isWhitespace }).joined(separator: " ")
        }
        func fits(_ text: String) -> Bool {
            !text.isEmpty && text.unicodeScalars.allSatisfy(CityGlyphRepertoire.supported.contains)
        }
        let input = normalized(city)
        if fits(input) { return input }
        if let known = catalog().map(normalized), fits(known) { return known }
        if let latin = input.applyingTransform(.toLatin, reverse: false).map(normalized) {
            if fits(latin) { return latin }
            let folded = latin.folding(options: [.diacriticInsensitive],
                                      locale: Locale(identifier: "en_US_POSIX"))
            if fits(folded) { return folded }
        }
        // Airport code is already visible. Do not display boxes or invent a city.
        return ""
    }
}
