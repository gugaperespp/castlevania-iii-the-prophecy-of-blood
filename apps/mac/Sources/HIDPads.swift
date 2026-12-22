import Foundation
import IOKit.hid
import GameController

// Controles USB/Bluetooth genéricos (Logitech Precision, controles tipo SNES, arcade...) que o
// GameController da Apple não reconhece. Lê direto pelo HID: botões, eixo X/Y e chapéu (hat).

final class HIDPads {
    static let shared = HIDPads()

    struct Pad {
        var name: String
        var buttons = Set<Int>()
        var x = 0.0, y = 0.0
        var hat = -1
        var dpad = Set<Int>()   // d-pad em forma de botões (usages 0x90-0x93)
    }

    private(set) var pads: [Int: Pad] = [:]
    private let manager = IOHIDManagerCreate(kCFAllocatorDefault, IOOptionBits(kIOHIDOptionsTypeNone))
    var onChange: (() -> Void)?

    // fabricantes que o GameController já lê (Microsoft, Sony, Nintendo, 8BitDo)
    private let handledByApple: Set<Int> = [0x045E, 0x054C, 0x057E, 0x2DC8]

    private init() {
        let match: [[String: Int]] = [
            [kIOHIDDeviceUsagePageKey: 1, kIOHIDDeviceUsageKey: 4],   // joystick
            [kIOHIDDeviceUsagePageKey: 1, kIOHIDDeviceUsageKey: 5],   // gamepad
            [kIOHIDDeviceUsagePageKey: 1, kIOHIDDeviceUsageKey: 8],   // multi-eixo
        ]
        IOHIDManagerSetDeviceMatchingMultiple(manager, match as CFArray)
        let ctx = Unmanaged.passUnretained(self).toOpaque()
        IOHIDManagerRegisterDeviceMatchingCallback(manager, { ctx, _, _, dev in
            Unmanaged<HIDPads>.fromOpaque(ctx!).takeUnretainedValue().added(dev)
        }, ctx)
        IOHIDManagerRegisterDeviceRemovalCallback(manager, { ctx, _, _, dev in
            Unmanaged<HIDPads>.fromOpaque(ctx!).takeUnretainedValue().removed(dev)
        }, ctx)
        IOHIDManagerRegisterInputValueCallback(manager, { ctx, _, _, value in
            Unmanaged<HIDPads>.fromOpaque(ctx!).takeUnretainedValue().input(value)
        }, ctx)
        IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetMain(), CFRunLoopMode.defaultMode.rawValue)
        IOHIDManagerOpen(manager, IOOptionBits(kIOHIDOptionsTypeNone))
    }

    private func key(_ d: IOHIDDevice) -> Int { Int(bitPattern: Unmanaged.passUnretained(d).toOpaque()) }

    private func prop(_ d: IOHIDDevice, _ k: String) -> Any? { IOHIDDeviceGetProperty(d, k as CFString) }

    private func added(_ d: IOHIDDevice) {
        let vendor = prop(d, kIOHIDVendorIDKey) as? Int ?? 0
        if handledByApple.contains(vendor) { return }
        let name = (prop(d, kIOHIDProductKey) as? String)?.trimmingCharacters(in: .whitespaces) ?? "Controle USB"
        pads[key(d)] = Pad(name: name)
        onChange?()
    }

    private func removed(_ d: IOHIDDevice) {
        pads.removeValue(forKey: key(d))
        onChange?()
    }

    private func input(_ v: IOHIDValue) {
        let el = IOHIDValueGetElement(v)
        let k = key(IOHIDElementGetDevice(el))
        guard var p = pads[k] else { return }
        let page = IOHIDElementGetUsagePage(el), usage = Int(IOHIDElementGetUsage(el))
        let iv = IOHIDValueGetIntegerValue(v)
        let lo = IOHIDElementGetLogicalMin(el), hi = IOHIDElementGetLogicalMax(el)
        func norm() -> Double { hi > lo ? Double(iv - lo) / Double(hi - lo) * 2 - 1 : 0 }
        if page == 9 {
            if iv != 0 { p.buttons.insert(usage) } else { p.buttons.remove(usage) }
        } else if page == 1 {
            switch usage {
            case 0x30: p.x = norm()
            case 0x31: p.y = norm()
            case 0x39: p.hat = (iv >= lo && iv <= hi && hi - lo >= 7) ? Int(iv - lo) : -1
            case 0x90...0x93: if iv != 0 { p.dpad.insert(usage) } else { p.dpad.remove(usage) }
            default: return
            }
        } else { return }
        pads[k] = p
    }

    var name: String? { pads.values.first?.name }
    var connected: Bool { !pads.isEmpty }

    var pressedButtons: Set<Int> { pads.values.reduce(into: Set<Int>()) { $0.formUnion($1.buttons) } }

    /// (cima, baixo, esquerda, direita)
    var directions: (Bool, Bool, Bool, Bool) {
        var u = false, d = false, l = false, r = false
        for p in pads.values {
            if p.y < -0.5 || [7, 0, 1].contains(p.hat) || p.dpad.contains(0x90) { u = true }
            if p.y > 0.5 || [3, 4, 5].contains(p.hat) || p.dpad.contains(0x91) { d = true }
            if p.x < -0.5 || [5, 6, 7].contains(p.hat) || p.dpad.contains(0x93) { l = true }
            if p.x > 0.5 || [1, 2, 3].contains(p.hat) || p.dpad.contains(0x92) { r = true }
        }
        return (u, d, l, r)
    }
}
