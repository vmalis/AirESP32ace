// AirESP32ace
// Created by VM, November 2026

import Foundation

enum AirportTimetable {
    static func shortTime(_ instant: Date, zoneID: String?) -> String {
        let formatter = DateFormatter()
        formatter.timeStyle = .short; formatter.dateStyle = .none
        let zone = zoneID.flatMap(TimeZone.init(identifier:))
        formatter.timeZone = zone ?? TimeZone(secondsFromGMT: 0)
        return formatter.string(from: instant) + (zone == nil ? " UTC" : "")
    }

    /// A DatePicker selection denotes a civil day as seen by the user, not an
    /// instant to convert to the origin zone. Only this step uses the Mac zone.
    static func day(_ selection: Date, pickerZone: TimeZone = .current) -> DateComponents {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = pickerZone
        return calendar.dateComponents([.year, .month, .day], from: selection)
    }

    static func matchesDay(_ selection: Date, departure: Date, originZone: String?) -> Bool {
        guard let zone = originZone.flatMap(TimeZone.init(identifier:)) else { return false }
        return day(selection) == day(departure, pickerZone: zone)
    }

    /// Fall-back folds and spring-forward gaps cannot identify a unique
    /// occurrence from an undated recurring local clock; require a dated feed.
    private static func instant(_ day: DateComponents, clock: String, zone: TimeZone) -> Date? {
        let hms = clock.split(separator: ":", omittingEmptySubsequences: false)
        guard (2...3).contains(hms.count), let hour = Int(hms[0]), (0...23).contains(hour),
              let minute = Int(hms[1]), (0...59).contains(minute),
              let second = hms.count == 3 ? Int(hms[2]) : 0, (0...59).contains(second)
        else { return nil }
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = zone
        var wall = day
        wall.hour = hour; wall.minute = minute; wall.second = second
        guard let candidate = calendar.date(from: wall),
              calendar.dateComponents([.year, .month, .day, .hour, .minute, .second], from: candidate) == wall else { return nil }
        // For a repeated civil time, the two instants differ by the offset
        // change (not necessarily an hour: e.g. Australia/Lord_Howe).
        let delta = zone.secondsFromGMT(for: candidate.addingTimeInterval(-86400)) -
            zone.secondsFromGMT(for: candidate.addingTimeInterval(86400))
        if delta > 0, [delta, -delta].contains(where: {
            calendar.dateComponents([.year, .month, .day, .hour, .minute, .second],
                                    from: candidate.addingTimeInterval(TimeInterval($0))) == wall
        }) { return nil }
        return candidate
    }

    static func recurringLeg(day selection: Date, departureClock: String, originZone: String?,
                             arrivalClock: String, destinationZone: String?,
                             durationMinutes: Double?, pickerZone: TimeZone = .current) -> (Date, Date)? {
        guard let origin = originZone.flatMap(TimeZone.init(identifier:)),
              let destination = destinationZone.flatMap(TimeZone.init(identifier:))
        else { return nil }
        let civil = day(selection, pickerZone: pickerZone)
        guard let depart = instant(civil, clock: departureClock, zone: origin) else { return nil }
        // Anchor arrival at the departure instant's day in the DESTINATION,
        // which can already be yesterday or tomorrow across the date line.
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = destination
        let start = calendar.startOfDay(for: depart)
        let candidates = (0...2).compactMap { shift -> (Date, DateComponents)? in
            guard let date = calendar.date(byAdding: .day, value: shift, to: start) else { return nil }
            return (date, day(date, pickerZone: destination))
        }
        var possible: [Date] = []
        for (idx, item) in candidates.enumerated() {
            if let arrival = instant(item.1, clock: arrivalClock, zone: destination) {
                if arrival > depart, arrival.timeIntervalSince(depart) <= 24 * 3600 { possible.append(arrival) }
            } else if possible.isEmpty && (idx == 0 || item.0.timeIntervalSince(depart) < 24 * 3600) {
                // Do not roll an ambiguous/nonexistent arrival into the following day.
                return nil
            }
        }
        guard let arrival = possible.min(by: { a, b in
            guard let durationMinutes, durationMinutes > 0 else { return a < b }
            return abs(a.timeIntervalSince(depart) - durationMinutes * 60) <
                   abs(b.timeIntervalSince(depart) - durationMinutes * 60)
        }) else { return nil }
        return (depart, arrival)
    }
}
