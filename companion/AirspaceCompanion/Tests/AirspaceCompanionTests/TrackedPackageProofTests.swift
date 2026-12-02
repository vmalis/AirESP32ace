import XCTest
import CoreLocation
@testable import AirspaceCompanion

final class TrackedPackageProofTests: XCTestCase {
    private let a = UUID(), b = UUID()
    private var flights: [TrackedPackageProof.Flight] { [.init(slot: 3, id: a, number: "XX123"), .init(slot: 1, id: b, number: "XX123")] }

    private func receipt(_ rows: Any?, activeID: UUID? = nil, includeSlot: Bool = true, generation: Bool = false) throws -> Data {
        var root: [String: Any] = ["deviceTrackingSupported":true,"preparedFlightCount":2,
                                   "planId":(activeID ?? a).uuidString,"flightNumber":"XX 123"]
        if includeSlot { root["deviceSlot"] = 3 }
        if let rows { root["preparedSlots"] = rows }
        if generation { root["assetGeneration"] = 0 }
        return try JSONSerialization.data(withJSONObject: root)
    }
    private var rows: [[String:Any]] { flights.map { ["deviceSlot":$0.slot,"planId":$0.id.uuidString,
        "flightNumber":$0.number,"routeMapMask":3,"routeFlagMask":3] } }

    func testFifthSlotProvesBothMapsAndFlagsEvenWhenOnlyFifthRemains() throws {
        let plans = (0..<5).map { TrackedPackageProof.Flight(slot: $0, id: UUID(), number: "ZZ17") }
        let names = plans.flatMap { f in ["route_globe","route_frame","flag_origin","flag_destination"].map { "\($0)_\(f.slot)" } }
        let proof = try TrackedPackageProof(flights: plans, activeID: plans[4].id)
        try proof.checkUSBAssetNames(names)
        XCTAssertEqual(USBConfigurationClient.packageRetainedSlotMask(assets: names.map { .init(name: $0, data: Data()) },
                           launchPackage: false, capacity: 5), 31)
        XCTAssertThrowsError(try proof.checkUSBAssetNames(Array(names.dropLast())))
        func receipt(_ rows: [[String: Any]]?, count: Int) throws -> Data {
            var value: [String:Any] = ["deviceTrackingSupported":true,"preparedFlightCapacity":5,
                "preparedFlightCount":count,"planId":plans[4].id.uuidString,"flightNumber":"ZZ17","deviceSlot":4]
            if let rows { value["preparedSlots"] = rows }
            return try JSONSerialization.data(withJSONObject:value)
        }
        var rows: [[String:Any]] = plans.map { ["deviceSlot":$0.slot,"planId":$0.id.uuidString,
            "flightNumber":$0.number,"routeMapMask":3,"routeFlagMask":3] }
        XCTAssertTrue(try proof.verify(receipt(rows, count: 5)))
        let solo = try TrackedPackageProof(flights: [plans[4]], activeID: plans[4].id)
        XCTAssertTrue(try solo.verify(receipt([rows[4]], count: 1)))
        XCTAssertThrowsError(try solo.verify(receipt(nil, count: 1)))
        rows[4]["routeMapMask"] = 1
        XCTAssertThrowsError(try proof.verify(receipt(rows, count: 5)))
    }

    func testFutureSlotMissingOneFlagFailsEvenWhenActiveFlightPasses() throws {
        let proof = try TrackedPackageProof(flights:flights, activeID:a)
        XCTAssertTrue(try proof.verify(receipt(Array(rows.reversed()))))
        var incomplete = rows; incomplete[1]["routeFlagMask"] = 1
        XCTAssertThrowsError(try proof.verify(receipt(incomplete)))
        XCTAssertThrowsError(try proof.verify(receipt([rows[0],rows[0]])))
        XCTAssertThrowsError(try proof.verify(receipt(rows,activeID:b))) // duplicate number, wrong departure
        var swapped = rows; swapped[1]["planId"] = a.uuidString
        XCTAssertThrowsError(try proof.verify(receipt(swapped)))
    }

    func testLegacyWithoutSlotReceiptsIsTransactionLevelOnlyAndNeverBypassesMalformedNewReceipt() throws {
        let proof = try TrackedPackageProof(flights:flights, activeID:a)
        XCTAssertFalse(try proof.verify(receipt(nil, includeSlot:false)))
        XCTAssertThrowsError(try proof.verify(receipt(nil,includeSlot:false),requireSlots:true))
        XCTAssertThrowsError(try proof.verify(receipt(nil,activeID:b,includeSlot:false)))
        XCTAssertThrowsError(try proof.verify(receipt(nil,generation:true)))
        XCTAssertThrowsError(try proof.verify(receipt(NSNull())))
        XCTAssertThrowsError(try proof.verify(receipt([["deviceSlot":1]])))
        XCTAssertThrowsError(try proof.verify(receipt(rows,includeSlot:false)))
    }

    func testNoSlotClampingAndEachEndpointIsRequired() throws {
        let proof = try TrackedPackageProof(flights:flights,activeID:a)
        XCTAssertThrowsError(try TrackedPackageProof(flights:[flights[0],.init(slot:3,id:b,number:"YY")],activeID:a))
        XCTAssertThrowsError(try TrackedPackageProof(flights:[.init(slot:5,id:a,number:"YY")],activeID:a))
        let names = flights.flatMap { f in
            ["route_globe","route_frame","flag_origin","flag_destination"].map { "\($0)_\(f.slot)" }
        }
        XCTAssertNoThrow(try proof.checkUSBAssetNames(names))
        XCTAssertThrowsError(try proof.checkUSBAssetNames(Array(names.dropLast()) + [names[0]]))
        let map = Data(repeating:1,count:466*466*2), flag = Data(repeating:1,count:3200)
        XCTAssertNoThrow(try TrackedPackageProof.checkImages(globe:map,frame:map,originFlag:flag,destinationFlag:flag))
        XCTAssertThrowsError(try TrackedPackageProof.checkImages(globe:map,frame:map,originFlag:flag,destinationFlag:Data(repeating:0,count:3200)))
        XCTAssertThrowsError(try TrackedPackageProof.checkImages(globe:map,frame:Data(),originFlag:flag,destinationFlag:flag))
    }

    func testEndpointCountryRecoveredWithoutProviderOrElseExplicitFailure() throws {
        var sf = Airport.sfo
        sf.countryCode = nil
        XCTAssertEqual(AirportCityCatalog.flagCountry(for:sf),"US")
        let bytes = try FlagRenderer.trackedEndpoint(sf)
        XCTAssertEqual(bytes.count,3200)
        XCTAssertTrue(bytes.contains(where: { $0 != 0 }))
        let mismatch = Airport(code: "SFO", name:"",city:"",coordinate:.init(latitude: 0,longitude: 0))
        XCTAssertNil(AirportCityCatalog.flagCountry(for:mismatch))
        XCTAssertThrowsError(try FlagRenderer.trackedEndpoint(mismatch))
    }
}
