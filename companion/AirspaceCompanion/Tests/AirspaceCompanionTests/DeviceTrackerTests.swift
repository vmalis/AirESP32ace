// AirESP32ace
// Created by VM, August 2026

import Foundation
import XCTest
@testable import AirspaceCompanion

final class DeviceTrackerTests: XCTestCase {
    func testBlankMacCredentialsDoNotClearDeviceFlightAwareKey() throws {
        let credentials = DeviceClient.DeviceConfigPayload.Credentials(
            openSky: .init(enabled: true, clientId: nil, clientSecret: nil),
            airLabs: .init(apiKey: nil),
            flightAware: .init(available: nil, apiKey: nil)
        )
        let object = try XCTUnwrap(JSONSerialization.jsonObject(
            with: JSONEncoder().encode(credentials)) as? [String: Any])
        let flightAware = try XCTUnwrap(object["flightAware"] as? [String: Any])
        XCTAssertTrue(flightAware.isEmpty)
    }

    func testPackagedAppAllowsPrivateDeviceHTTPWithoutDisablingInternetATS() throws {
        let scriptURL = URL(fileURLWithPath: #filePath)
            .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
            .appendingPathComponent("scripts/build_app_bundle.sh")
        let script = try String(contentsOf: scriptURL, encoding: .utf8)
        let start = try XCTUnwrap(script.range(of: "<?xml version=\"1.0\""))
        let end = try XCTUnwrap(script.range(of: "</plist>", range: start.lowerBound..<script.endIndex))
        let data = Data(script[start.lowerBound..<end.upperBound].utf8)
        let plist = try XCTUnwrap(PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any])
        let ats = try XCTUnwrap(plist["NSAppTransportSecurity"] as? [String: Any])
        XCTAssertEqual(ats["NSAllowsLocalNetworking"] as? Bool, true)
        XCTAssertNil(ats["NSAllowsArbitraryLoads"])
        XCTAssertFalse(try XCTUnwrap(plist["NSLocalNetworkUsageDescription"] as? String).isEmpty)
        let exceptions = try XCTUnwrap(ats["NSExceptionDomains"] as? [String: [String: Any]])
        XCTAssertEqual(Set(exceptions.keys), Set(["10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"]))
        for entry in exceptions.values {
            XCTAssertEqual(entry["NSExceptionAllowsInsecureHTTPLoads"] as? Bool, true)
        }
    }

    func testQueueCarriesEveryExactOccurrenceAndGeographicRoute() throws {
        let departure = Date(timeIntervalSince1970: 1_789_252_560)
        var flight = TrackedFlight.airPremiaYP111
        flight.scheduledDeparture = departure
        let plans = (0..<5).map { index in
            PlannedFlight(flightNumber: flight.marketingNumber, departureDate: departure,
                scheduledDeparture: departure.addingTimeInterval(Double(index) * 86400),
                deviceSlot: index, selectedOriginCode: "ICN", selectedDestinationCode: "SFO",
                selectedDeparture: departure.addingTimeInterval(Double(index) * 86400),
                selectedProviderIdentifier: "exact-flight-\(index)")
        }
        let data = try DeviceClient().encodedTrackerQueue(
            flights: plans.map { (plan: $0, flight: flight) },
            credentials: .init(openSky: .init(enabled: true, clientId: "test-id", clientSecret: "test-secret"),
                airLabs: .init(apiKey: "test-airlabs"), flightAware: .init(available: true, apiKey: "test-flightaware")))
        let root = try XCTUnwrap(JSONSerialization.jsonObject(with: data) as? [String: Any])
        let queue = try XCTUnwrap(root["trackerQueue"] as? [[String: Any]])
        XCTAssertEqual(queue.count, 5)
        try TrackerSlots.checkQueueBytes(data.count, advertised: 5)
        for (index, item) in queue.enumerated() {
            let tracking = try XCTUnwrap(item["tracking"] as? [String: Any])
            XCTAssertEqual(item["deviceSlot"] as? Int, index)
            XCTAssertEqual(tracking["providerId"] as? String, "exact-flight-\(index)")
            XCTAssertEqual(tracking["planId"] as? String, plans[index].id.uuidString)
            XCTAssertEqual(tracking["originLongitude"] as? Double, flight.origin.coordinate.longitude)
            XCTAssertEqual(tracking["destinationLongitude"] as? Double, flight.destination.coordinate.longitude)
            XCTAssertEqual((item["routePoints"] as? [Any])?.count, 24)
        }
        let credentials = try XCTUnwrap(root["trackerCredentials"] as? [String: Any])
        XCTAssertEqual((credentials["flightAware"] as? [String: Any])?["apiKey"] as? String, "test-flightaware")
    }

    func testFifthSlotIsStableThroughConfigurationRoundTripAndReuse() throws {
        let now = Date()
        var plans = (0..<4).map { i in
            PlannedFlight(flightNumber: "XX10\(i)", departureDate: now.addingTimeInterval(Double(i + 1) * 86400),
                          deviceSlot: i)
        }
        var fifth = PlannedFlight(flightNumber: "XX200", departureDate: now.addingTimeInterval(6 * 86400))
        fifth.deviceSlot = try XCTUnwrap(TrackerSlots.next(used: plans.map(\.deviceSlot)))
        XCTAssertEqual(fifth.deviceSlot, 4)
        fifth.scheduledDeparture = fifth.departureDate
        fifth.estimatedArrival = fifth.departureDate.addingTimeInterval(3600)
        XCTAssertNil(PlannedFlightSchedule.conflict(for: fifth, among: plans))
        plans.append(fifth)
        let clash = PlannedFlight(flightNumber: "XX201", departureDate: fifth.departureDate,
            scheduledDeparture: fifth.scheduledDeparture, estimatedArrival: fifth.estimatedArrival)
        XCTAssertEqual(PlannedFlightSchedule.conflict(for: clash, among: plans)?.id, fifth.id)
        XCTAssertNil(TrackerSlots.next(used: plans.map(\.deviceSlot)))

        let saved = try JSONEncoder().encode(plans.map(SharedConfiguration.TrackedFlightPlan.init))
        let loaded = try JSONDecoder().decode([SharedConfiguration.TrackedFlightPlan].self, from: saved).map(\.plannedFlight)
        XCTAssertEqual(loaded.map(\.id), plans.map(\.id))
        XCTAssertEqual(loaded.map(\.deviceSlot), [0,1,2,3,4])
        plans.remove(at: 2)
        XCTAssertEqual(TrackerSlots.next(used: plans.map(\.deviceSlot)), 2)
        XCTAssertEqual(plans.last?.deviceSlot, 4)
    }

    func testFirmwareCapacityAndWireSizeFailClosedBeforeTransfer() throws {
        func capacity(_ fields: String) throws -> Int? {
            try JSONDecoder().decode(DeviceTrackerSnapshot.self, from: Data(
                "{\"deviceTrackingSupported\":true,\"preparedFlightCount\":0\(fields)}".utf8)).preparedFlightCapacity
        }
        let old = try capacity("")
        let new = try capacity(",\"preparedFlightCapacity\":5")
        try TrackerSlots.validate([0,1,2,3], advertised: old)
        try TrackerSlots.validate([0,1,2,3,4], advertised: new)
        for slots: [Int?] in [[0,1,2,3,4], [4], [0,4]] {
            XCTAssertTrue(TrackerSlots.needsExtendedCapacity(slots))
            XCTAssertThrowsError(try TrackerSlots.validate(slots, advertised: old))
        }
        for bad in [0,-1] { XCTAssertThrowsError(try TrackerSlots.validate([0], advertised: bad)) }
        XCTAssertThrowsError(try capacity(",\"preparedFlightCapacity\":\"5\""))
        XCTAssertThrowsError(try TrackerSlots.validate([5], advertised: 100))
        XCTAssertThrowsError(try TrackerSlots.validate([0,1,2,3,4,5], advertised: new))
        try TrackerSlots.checkQueueBytes(30 * 1024, advertised: new)
        XCTAssertThrowsError(try TrackerSlots.checkQueueBytes(30 * 1024 + 1, advertised: new))
        XCTAssertThrowsError(try TrackerSlots.checkQueueBytes(20 * 1024 + 1, advertised: old))
        XCTAssertThrowsError(try DeviceClient().encodedState(style: .cartographicGlass, routeProgress: 0,
            flight: .airPremiaYP111, deviceSlot: 5))
    }

    func testFiveLongRangeRoutesFitWithMaximumTimeZoneSteps() throws {
        let start = Date(), departure = start.addingTimeInterval(5.4 * 365.25 * 86400)
        func airport(_ code: String, _ zone: String) -> Airport {
            Airport(code: code, name: "Long test airport", city: "Long test city",
                    coordinate: .init(latitude: 50, longitude: 8), countryCode: nil, timeZoneIdentifier: zone)
        }
        let pairs = (0..<5).map { i -> (plan: PlannedFlight, flight: TrackedFlight) in
            let dep = departure.addingTimeInterval(Double(i) * 86400)
            let f = TrackedFlight(airlineName: "Synthetic Airline", marketingNumber: "XX80\(i)", operationalCallsign: "ZZZ80\(i)",
                aircraftType: "Long-range aircraft", origin: airport("ZZZ","America/New_York"),
                destination: airport("YYY","Europe/Berlin"), scheduleSummary: "", durationSummary: "", distanceSummary: "",
                liveStatusSummary: "Scheduled", dataSourceSummary: "Fixture", routeProgress: 0.25, lastUpdated: start,
                altitudeMeters: 11275, groundSpeedKPH: 1000, headingDegrees: 90, scheduledDeparture: dep,
                estimatedArrival: dep.addingTimeInterval(3600), originTerminal: "1", originGate: "A10",
                destinationTerminal: "2", destinationGate: "B20")
            return (.init(flightNumber: f.marketingNumber, departureDate: dep, scheduledDeparture: dep, deviceSlot: i,
                selectedOriginCode: f.origin.code, selectedDestinationCode: f.destination.code,
                selectedDeparture: dep, selectedProviderIdentifier: "synthetic-" + String(repeating: "x", count: 70)),f)
        }
        let credentials = DeviceClient.DeviceConfigPayload.Credentials(openSky: .init(enabled: true, clientId: nil, clientSecret: nil),
            airLabs: .init(apiKey: nil), flightAware: .init(available: nil, apiKey: nil))
        let data = try DeviceClient().encodedTrackerQueue(flights: pairs, credentials: credentials)
        let root = try XCTUnwrap(JSONSerialization.jsonObject(with: data) as? [String: Any])
        let rows = try XCTUnwrap(root["trackerQueue"] as? [[String:Any]])
        XCTAssertEqual(rows.count, 5)
        for row in rows {
            let details = try XCTUnwrap(row["tracking"] as? [String:Any])
            for key in ["originOffsetSteps","destinationOffsetSteps"] {
                XCTAssertTrue((11...12).contains((details[key] as? [[Int]])?.count ?? 0))
            }
            XCTAssertEqual((row["routePoints"] as? [Any])?.count, 24)
        }
        try TrackerSlots.checkQueueBytes(data.count, advertised: 5)
        print("Five synthetic 24-point routes with long time-zone histories: \(data.count) payload bytes")
        XCTAssertThrowsError(try DeviceClient().encodedTrackerQueue(flights: pairs + [pairs[0]], credentials: credentials))
        XCTAssertThrowsError(try DeviceClient().encodedTrackerQueue(flights: [pairs[4],pairs[4]], credentials: credentials))
    }

    func testDeviceRuntimeUpdatesPreviewAndPreservesSelectedRoute() throws {
        let json = """
        {"deviceTrackingSupported":true,"preparedFlightCount":2,
         "flightNumber":"YP111","status":"En route (estimated)","journeyPhase":"enroute",
         "routeProgress":0.52,"altitudeMeters":10973,"speedKPH":1015,"headingDegrees":264,
         "checkedUnix":1789275211,"source":"OpenSky","estimatedPosition":true,
         "estimatedArrivalUnix":1789297740,"destinationGate":"10"}
        """
        let snapshot = try JSONDecoder().decode(DeviceTrackerSnapshot.self, from: Data(json.utf8))
        let initial = TrackedFlight.airPremiaYP111
        let flight = snapshot.updating(initial)
        XCTAssertEqual(flight.routeProgress, 0.52)
        XCTAssertEqual(flight.groundSpeedKPH, 1015)
        XCTAssertEqual(flight.destinationGate, "10")
        XCTAssertEqual(flight.origin, initial.origin)
        XCTAssertEqual(flight.destination, initial.destination)
        XCTAssertTrue(flight.dataSourceSummary.contains("estimated"))
    }

    func testEmptyDeviceQueueIsReadableWithoutInventingAFlight() throws {
        let snapshot = try JSONDecoder().decode(DeviceTrackerSnapshot.self,
            from: Data(#"{"deviceTrackingSupported":true,"preparedFlightCount":0}"#.utf8))
        XCTAssertNil(snapshot.planId)
        XCTAssertNil(snapshot.routeProgress)
    }
}
