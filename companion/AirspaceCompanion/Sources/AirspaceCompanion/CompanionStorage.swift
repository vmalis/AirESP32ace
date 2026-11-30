// AirESP32ace
// Created by VM, November 2026

import Foundation

/// A test runner is not a separate macOS user. Resolve storage *before* any
/// model's property initializers can load, prune or persist personal state.
enum CompanionStorage {
    static let testRoot: URL? = {
        let process = ProcessInfo.processInfo
        let testing = process.environment["AIRSPACE_ISOLATED_STORAGE"] == "1" ||
            process.environment["XCTestConfigurationFilePath"] != nil ||
            process.processName == "xctest" || NSClassFromString("XCTestCase") != nil ||
            Bundle.allBundles.contains { $0.bundleURL.pathExtension == "xctest" }
        guard testing else { return nil }
        let dir = FileManager.default.temporaryDirectory
            .appendingPathComponent("AirESP32ace-XCTest-" + UUID().uuidString, isDirectory: true)
        do {
            try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: false,
                                                    attributes: [.posixPermissions: 0o700])
        } catch {
            preconditionFailure("Cannot create isolated AirESP32ace test storage")
        }
        return dir
    }()

    static func directory(_ location: FileManager.SearchPathDirectory, fallback: @autoclosure () -> URL) -> URL {
        if let testRoot {
            switch location {
            case .applicationSupportDirectory: return testRoot.appendingPathComponent("Application Support", isDirectory: true)
            case .cachesDirectory: return testRoot.appendingPathComponent("Caches", isDirectory: true)
            case .picturesDirectory: return testRoot.appendingPathComponent("Pictures", isDirectory: true)
            default: preconditionFailure("Unmapped test storage directory")
            }
        }
        return FileManager.default.urls(for: location, in: .userDomainMask).first ?? fallback()
    }

    private static let memory = MemoryPreferences()
    static var defaults: any CompanionPreferences {
        if testRoot != nil { return memory }
        return UserDefaults.standard
    }
}

protocol CompanionPreferences: AnyObject {
    func object(forKey key: String) -> Any?
    func string(forKey key: String) -> String?
    func stringArray(forKey key: String) -> [String]?
    func data(forKey key: String) -> Data?
    func bool(forKey key: String) -> Bool
    func double(forKey key: String) -> Double
    func set(_ value: Any?, forKey key: String)
}

extension UserDefaults: CompanionPreferences {}

/// Even a randomly named UserDefaults suite can read global defaults and
/// create preference files under the user's Library. Use no CFPreferences
/// domain at all in tests, including when asynchronous model tasks finish.
private final class MemoryPreferences: CompanionPreferences, @unchecked Sendable {
    private let lock = NSLock()
    private var values: [String: Any] = [:]
    func object(forKey key: String) -> Any? { lock.withLock { values[key] } }
    func string(forKey key: String) -> String? { object(forKey: key) as? String }
    func stringArray(forKey key: String) -> [String]? { object(forKey: key) as? [String] }
    func data(forKey key: String) -> Data? { object(forKey: key) as? Data }
    func bool(forKey key: String) -> Bool { (object(forKey: key) as? NSNumber)?.boolValue ?? false }
    func double(forKey key: String) -> Double { (object(forKey: key) as? NSNumber)?.doubleValue ?? 0 }
    func set(_ value: Any?, forKey key: String) { lock.withLock { values[key] = value } }
}
