// AirESP32ace
// Created by VM, November 2026

import Foundation
import XCTest
@testable import AirspaceCompanion

final class StorageIsolationTests: XCTestCase {
    @MainActor func testModelCredentialAndPreferenceStoresAreIsolated() throws {
        let root = try XCTUnwrap(CompanionStorage.testRoot)
        let support = root.appendingPathComponent("Application Support", isDirectory: true)
        XCTAssertEqual(SharedConfigurationStore.fileURL, support.appendingPathComponent("AirspaceCompanion/airspace_config.json"))
        XCTAssertFalse(CompanionStorage.defaults is UserDefaults)
        let marker = "test-only-" + UUID().uuidString
        let creds = LocalCredentialStore(service: "AirspaceCompanion")
        defer {
            creds.remove(for: marker)
            CompanionStorage.defaults.set(nil, forKey: marker)
        }
        creds.set(marker, for: marker)
        XCTAssertEqual(creds.string(for: marker), marker)
        let data = try Data(contentsOf: support.appendingPathComponent("AirspaceCompanion/credentials.json"))
        XCTAssertEqual(try JSONDecoder().decode([String: String].self, from: data)[marker], marker)
        CompanionStorage.defaults.set(marker, forKey: marker)
        XCTAssertEqual(CompanionStorage.defaults.string(forKey: marker), marker)
        _ = CompanionModel(resumeSavedMonitoring: false)
        XCTAssertTrue(FileManager.default.fileExists(atPath: SharedConfigurationStore.fileURL.path))
    }
}
