// AirESP32ace
// Created by VM, November 2026

import CoreLocation
import Foundation
import XCTest
@testable import AirspaceCompanion

final class AirportTimetableTests: XCTestCase {
    let pacific = TimeZone(identifier: "America/Los_Angeles")!
    func utc(_ text: String) -> Date { ISO8601DateFormatter().date(from: text)! }
    func airport(_ code: String, _ lat: Double, _ lon: Double, _ country: String,
                 supplied: String? = nil) -> Airport {
        Airport(code: code, name: "", city: "", coordinate: .init(latitude: lat, longitude: lon),
                countryCode: country, timeZoneIdentifier: supplied)
    }

    func testGermanCivilTimesNeverBecomePacificTimes() throws {
        let dus = airport("DUS", 51.281, 6.767, "DE")
        let muc = airport("EDDM", 48.354, 11.786, "DE", supplied: "Invalid/Zone")
        for picker in [pacific, TimeZone(identifier: "Pacific/Auckland")!] {
            var calendar = Calendar(identifier: .gregorian)
            calendar.timeZone = picker
            let selected = try XCTUnwrap(calendar.date(from: .init(year: 2024, month: 1, day: 15, hour: 12)))
            let times = try XCTUnwrap(AirportTimetable.recurringLeg(day: selected,
                departureClock: "10:13", originZone: dus.timeZoneIdentifier,
                arrivalClock: "11:18", destinationZone: muc.timeZoneIdentifier,
                durationMinutes: 65, pickerZone: picker))
            XCTAssertEqual(times.0, utc("2024-01-15T09:13:00Z"))
            XCTAssertEqual(times.1, utc("2024-01-15T10:18:00Z"))
        }
    }

    func testGeneralLookupIsConservativeAndPreservesProviderZone() throws {
        let kathmandu = airport("KTM", 27.697, 85.359, "NP")
        let zone = try XCTUnwrap(kathmandu.timeZoneIdentifier.flatMap(TimeZone.init(identifier:)))
        XCTAssertEqual(zone.secondsFromGMT(for: utc("2026-11-28T00:00:00Z")), 20700)
        XCTAssertNil(airport("DUS", 12.0, 30.0, "DE").timeZoneIdentifier)
        XCTAssertNil(airport("DUS", 51.281, 6.767, "US").timeZoneIdentifier)
        XCTAssertNil(airport("ZZZZ", 27.697, 85.359, "NP").timeZoneIdentifier)
        XCTAssertEqual(airport("ZZZZ", 27.697, 85.359, "NP", supplied: "Asia/Kathmandu").timeZoneIdentifier, "Asia/Kathmandu")
        XCTAssertNil(AirportTimetable.recurringLeg(day: Date(), departureClock: "18:00", originZone: nil,
            arrivalClock: "20:00", destinationZone: "UTC", durationMinutes: nil))
    }

    func testOvernightOnDSTSpringTransitionAndDateLine() throws {
        let spring = try XCTUnwrap(AirportTimetable.recurringLeg(day: utc("2026-03-28T12:00:00Z"),
            departureClock: "23:30", originZone: "Europe/Berlin",
            arrivalClock: "03:30", destinationZone: "Europe/Berlin", durationMinutes: 180, pickerZone: pacific))
        XCTAssertEqual(spring.1, utc("2026-03-29T01:30:00Z"))
        XCTAssertEqual(spring.1.timeIntervalSince(spring.0), 10800)
        let dateline = try XCTUnwrap(AirportTimetable.recurringLeg(day: utc("2026-11-28T12:00:00Z"),
            departureClock: "08:00", originZone: "Pacific/Auckland",
            arrivalClock: "17:00", destinationZone: "Pacific/Honolulu", durationMinutes: nil, pickerZone: pacific))
        XCTAssertEqual(dateline.0, utc("2026-11-27T19:00:00Z"))
        XCTAssertEqual(dateline.1, utc("2026-11-28T03:00:00Z"))
    }

    func testUnresolvedClockChangeCannotCreateAFlight() {
        for civilDay in ["2026-03-29", "2026-10-25"] {
            XCTAssertNil(AirportTimetable.recurringLeg(day: utc("\(civilDay)T12:00:00Z"),
                departureClock: "02:30", originZone: "Europe/Berlin",
                arrivalClock: "05:00", destinationZone: "Europe/Berlin", durationMinutes: nil, pickerZone: pacific))
        }
    }

    func testLegacyCacheEnrichesZoneWithoutMovingAnAbsoluteInstant() throws {
        let encoded = """
        {"code":"DUS","name":"","city":"","coordinate":{"latitude":51.281,"longitude":6.767},"countryCode":"DE"}
        """
        let legacy = try JSONDecoder().decode(Airport.self, from: Data(encoded.utf8))
        XCTAssertFalse(legacy.hadValidatedTimeZone)
        XCTAssertEqual(legacy.timeZoneIdentifier, "Europe/Berlin")
        let now = utc("2026-11-28T12:00:00Z")
        var f = TrackedFlight(airlineName: "", marketingNumber: "XX100", operationalCallsign: "", aircraftType: "",
                origin: legacy, destination: legacy, scheduleSummary: "", durationSummary: "", distanceSummary: "",
                liveStatusSummary: "Scheduled", dataSourceSummary: "AirLabs fallback", lastUpdated: nil,
                scheduledDeparture: now, estimatedArrival: now.addingTimeInterval(3600))
        XCTAssertTrue(f.needsLegacyScheduleCheck(at: now))
        XCTAssertEqual(f.scheduledDeparture, now)
        f.actualArrival = now
        XCTAssertFalse(f.needsLegacyScheduleCheck(at: now))
        f.actualArrival = nil; f.scheduleTimeBasisVerified = true
        XCTAssertFalse(f.needsLegacyScheduleCheck(at: now))
    }
}
