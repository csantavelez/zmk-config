// Sends the Mac's current track to the macro pad over Bluetooth.
// Built and installed by install.sh; track.js finds the track.

import CoreBluetooth
import Foundation

// Keep in step with src/claude_pad_status.c.
let padName = "Claude Pad"
let trackService = CBUUID(string: "83076F73-5987-4A01-B074-EA0BE9DEDF35")
let trackCharacteristic = CBUUID(string: "83076F74-5987-4A01-B074-EA0BE9DEDF35")
// ZMK always has this one. Searching by the keyboard service (1812) finds nothing.
let deviceInformationService = CBUUID(string: "180A")
let writeSize = 20  // fits the smallest Bluetooth packet

func log(_ message: String) {
    FileHandle.standardError.write(Data("\(Date()) \(message)\n".utf8))
}

final class Pad: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    private var central: CBCentralManager!
    private var peripheral: CBPeripheral?
    private var characteristic: CBCharacteristic?
    private var line = ""

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    /// Called every few seconds, which is also what retries the connection.
    func show(_ newLine: String) {
        let changed = newLine != line
        line = newLine
        if peripheral == nil {
            connect()
        } else if changed {
            send()
        }
    }

    /// The pad is already connected to the Mac as a keyboard, so there is
    /// nothing to scan for; this joins that connection.
    private func connect() {
        guard central.state == .poweredOn,
            let pad = central.retrieveConnectedPeripherals(withServices: [deviceInformationService])
                .first(where: { $0.name == padName })
        else { return }
        peripheral = pad
        pad.delegate = self
        central.connect(pad)
    }

    private func send() {
        guard let peripheral, let characteristic, !line.isEmpty else { return }
        // The leading newline ends any line a dropped connection cut short.
        let bytes = Array("\n\(line)\n".utf8)
        for start in stride(from: 0, to: bytes.count, by: writeSize) {
            let chunk = Data(bytes[start..<min(start + writeSize, bytes.count)])
            peripheral.writeValue(chunk, for: characteristic, type: .withResponse)
        }
    }

    private func forget() {
        peripheral = nil
        characteristic = nil
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn: connect()
        case .unauthorized:
            log("not allowed to use Bluetooth: System Settings > Privacy & Security > Bluetooth")
        default: forget()
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect pad: CBPeripheral) {
        log("connected")
        pad.discoverServices([trackService])
    }

    func centralManager(
        _ central: CBCentralManager, didFailToConnect pad: CBPeripheral, error: Error?
    ) {
        log("could not connect: \(String(describing: error))")
        forget()
    }

    func centralManager(
        _ central: CBCentralManager, didDisconnectPeripheral pad: CBPeripheral, error: Error?
    ) {
        log("disconnected")
        forget()
    }

    func peripheral(_ pad: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = pad.services?.first(where: { $0.uuid == trackService }) else {
            log("the pad has no track service; is its firmware up to date?")
            return
        }
        pad.discoverCharacteristics([trackCharacteristic], for: service)
    }

    func peripheral(
        _ pad: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?
    ) {
        characteristic = service.characteristics?.first { $0.uuid == trackCharacteristic }
        log(characteristic == nil ? "track characteristic missing" : "ready")
        send()
    }

    func peripheral(_ pad: CBPeripheral, didModifyServices services: [CBService]) {
        characteristic = nil
        pad.discoverServices([trackService])
    }

    func peripheral(
        _ pad: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?
    ) {
        if let error { log("write failed: \(error)") }
    }
}

let pad = Pad()

let reader = Process()
reader.executableURL = URL(fileURLWithPath: "/usr/bin/osascript")
reader.arguments = ["-l", "JavaScript", Bundle.main.path(forResource: "track", ofType: "js")!]
let output = Pipe()
reader.standardOutput = output
// launchd starts this again, so a dead reader just means a fresh start.
reader.terminationHandler = { _ in
    log("track.js stopped")
    exit(1)
}
try reader.run()

let reading = Task { @MainActor in
    for try await line in output.fileHandleForReading.bytes.lines {
        pad.show(line)
    }
}
RunLoop.main.run()
