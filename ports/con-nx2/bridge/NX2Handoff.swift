#if os(Linux) || os(macOS)
import Foundation
import SoleEngine

// Use the original Con sign-in, entitlement and allocation flow. Only an
// allocated CloudStreamSlot is passed to the one-shot, local encrypted helper.
enum NX2Handoff {
    struct Failure: LocalizedError {
        var errorDescription: String? { "Switch 2 session handoff failed." }
    }
    static func send(_ slot: CloudStreamSlot) async throws {
        let env = ProcessInfo.processInfo.environment
        guard let helper = env["CON_NX2_HELPER"], helper.hasPrefix("/"),
              let target = env["CON_NX2_TARGET"],
              let port = env["CON_NX2_PORT"].flatMap(Int.init),
              let key = env["CON_NX2_KEY"], key.count == 64 else { throw Failure() }
        let fields: [String: Any] = [
            "host": slot.host,"port": Int(slot.port),"prefix": Int(slot.packetPrefix),
            "ps5": slot.isPS5 ? 1 : 0,"mtuIn": slot.mtuIn,"mtuOut": slot.mtuOut,
            "rttMs": slot.rttMs,"sessionID": slot.sessionID,
            "launchSpecification": slot.launchSpecification,"handshakeKey": slot.handshakeKey.base64EncodedString()
        ]
        let data = try JSONSerialization.data(withJSONObject: ["slot":fields,"target":target,"port":port,"key":key])
        try await Task.detached {
            let process = Process(), pipe = Pipe()
            process.executableURL = URL(fileURLWithPath: "/usr/bin/env")
            process.arguments = ["python3",helper]
            var clean = ProcessInfo.processInfo.environment
            clean.removeValue(forKey: "CON_NX2_KEY")
            process.environment = clean
            process.standardInput = pipe
            try process.run()
            try pipe.fileHandleForWriting.write(contentsOf: data)
            try pipe.fileHandleForWriting.close()
            process.waitUntilExit()
            guard process.terminationStatus == 0 else { throw Failure() }
        }.value
    }
}
#endif
