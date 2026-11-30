// AirESP32ace
// Created by VM, November 2026

import XCTest
@testable import AirspaceCompanion

final class InstrumentCityTextTests: XCTestCase {
    func testCatalogAccentsAndCanonicalEquivalence() {
        for name in ["Düsseldorf", "DÜSSELDORF", "São Paulo", "Cancún", "Reykjavík",
                     "Łódź", "Șelimbăr", "Pape’ete", "Huế", "Mȩcika", "Bogotá"] {
            XCTAssertEqual(InstrumentCityText.label(name.decomposedStringWithCanonicalMapping), name)
            XCTAssertTrue(InstrumentCityText.label(name).unicodeScalars.elementsEqual(name.unicodeScalars))
        }
    }

    func testUnknownScriptsUseKnownNameOrLatinTransliteration() {
        XCTAssertEqual(InstrumentCityText.label("東京", catalog: { "Tokyo" }), "Tokyo")
        let latin = InstrumentCityText.label("Москва")
        XCTAssertEqual(latin, "Moskva")
        XCTAssertEqual(InstrumentCityText.label("🛫"), "")
        XCTAssertEqual(InstrumentCityText.label("São\u{a0}Paulo"), "São Paulo")
    }
}
