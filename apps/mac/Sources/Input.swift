import AppKit
import GameController

enum NesButton: String, CaseIterable, Identifiable {
    case up, down, left, right, b, a, select, start
    var id: String { rawValue }

    // ids do joypad libretro
    var retroId: Int {
        switch self {
        case .b: return 0; case .select: return 2; case .start: return 3
        case .up: return 4; case .down: return 5; case .left: return 6; case .right: return 7
        case .a: return 8
        }
    }
    var isDirection: Bool { [.up, .down, .left, .right].contains(self) }

    var label: String {
        switch self {
        case .up: return L("Cima", "Up")
        case .down: return L("Baixo", "Down")
        case .left: return L("Esquerda", "Left")
        case .right: return L("Direita", "Right")
        case .b: return "B"
        case .a: return "A"
        case .select: return "Select"
        case .start: return "Start"
        }
    }
    var hint: String {
        switch self {
        case .b: return L("chicote", "whip")
        case .a: return L("pulo", "jump")
        case .select: return L("troca de parceiro", "switch partner")
        case .start: return L("pausa e menu do jogo", "pause and game menu")
        default: return ""
        }
    }
}

final class InputManager: ObservableObject {
    static let shared = InputManager()

    static let defaultKeys: [NesButton: UInt16] = [
        .up: 126, .down: 125, .left: 123, .right: 124,
        .b: 6 /* Z */, .a: 7 /* X */, .select: 60 /* Shift dir. */, .start: 36 /* Return */,
    ]
    static let defaultPad: [NesButton: String] = [
        .b: GCInputButtonA, .a: GCInputButtonB, .select: GCInputButtonOptions, .start: GCInputButtonMenu,
    ]

    @Published var keys: [NesButton: UInt16] = [:]
    @Published var keyNames: [NesButton: String] = [:]
    @Published var pad: [NesButton: String] = [:]
    // controles genéricos (HID): número do botão; padrão no estilo de um controle de 4 botões
    static let defaultHID: [NesButton: Int] = [.b: 2, .a: 3, .select: 9, .start: 10]
    @Published var padHID: [NesButton: Int] = [:]
    @Published var capturing: (button: NesButton, pad: Bool)?
    @Published var controllerName: String?

    var gameActive = false
    var onEscape: (() -> Bool)?   // true = o app usou o Esc

    private var down = Set<UInt16>()
    private var padBits: UInt16 = 0
    private var navPrev: UInt16 = 0
    private var waitRelease = true
    private var captureBaseline = Set<String>()
    private var captureBaselineHID = Set<Int>()
    private var lock = os_unfair_lock()
    private var _mask: UInt16 = 0
    var mask: UInt16 { os_unfair_lock_lock(&lock); defer { os_unfair_lock_unlock(&lock) }; return _mask }

    private init() {
        load()
        NotificationCenter.default.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] _ in self?.refreshController() }
        NotificationCenter.default.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { [weak self] _ in self?.refreshController() }
        NotificationCenter.default.addObserver(forName: NSApplication.didResignActiveNotification, object: nil, queue: .main) { [weak self] _ in
            self?.down.removeAll(); self?.update()
        }
        GCController.startWirelessControllerDiscovery {}
        let t = Timer(timeInterval: 1.0 / 120.0, repeats: true) { [weak self] _ in self?.pollPad() }
        RunLoop.main.add(t, forMode: .common)
        HIDPads.shared.onChange = { [weak self] in self?.refreshController() }
        refreshController()
        NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .keyUp, .flagsChanged]) { [weak self] e in
            self?.handle(e) ?? e
        }
    }

    // MARK: persistência
    private func load() {
        let d = UserDefaults.standard
        keys = Self.defaultKeys
        pad = Self.defaultPad
        padHID = Self.defaultHID
        if let h = d.dictionary(forKey: "padHID") as? [String: Int] {
            for (n, c) in h { if let b = NesButton(rawValue: n) { padHID[b] = c } }
        }
        if let k = d.dictionary(forKey: "keys") as? [String: Int] {
            for (n, c) in k { if let b = NesButton(rawValue: n) { keys[b] = UInt16(c) } }
        }
        if let p = d.dictionary(forKey: "pad") as? [String: String] {
            for (n, c) in p { if let b = NesButton(rawValue: n) { pad[b] = c } }
        }
        keyNames = [:]
        for (b, c) in keys { keyNames[b] = Self.name(of: c) }
        if let names = d.dictionary(forKey: "keyNames") as? [String: String] {
            for (n, v) in names { if let b = NesButton(rawValue: n), keyNames[b] == nil || keyNames[b]!.hasPrefix("#") { keyNames[b] = v } }
        }
    }

    private func save() {
        let d = UserDefaults.standard
        d.set(Dictionary(uniqueKeysWithValues: keys.map { ($0.key.rawValue, Int($0.value)) }), forKey: "keys")
        d.set(Dictionary(uniqueKeysWithValues: pad.map { ($0.key.rawValue, $0.value) }), forKey: "pad")
        d.set(Dictionary(uniqueKeysWithValues: padHID.map { ($0.key.rawValue, $0.value) }), forKey: "padHID")
        d.set(Dictionary(uniqueKeysWithValues: keyNames.map { ($0.key.rawValue, $0.value) }), forKey: "keyNames")
    }

    func restoreDefaults() {
        UserDefaults.standard.removeObject(forKey: "keys")
        UserDefaults.standard.removeObject(forKey: "pad")
        UserDefaults.standard.removeObject(forKey: "padHID")
        UserDefaults.standard.removeObject(forKey: "keyNames")
        load()
    }

    func beginCapture(_ b: NesButton, pad isPad: Bool) {
        capturing = (b, isPad)
        captureBaseline = pressedPadButtons()
        captureBaselineHID = HIDPads.shared.pressedButtons
    }
    func cancelCapture() { capturing = nil }

    // MARK: teclado
    private static let modifierFlag: [UInt16: NSEvent.ModifierFlags] = [
        56: .shift, 60: .shift, 59: .control, 62: .control, 58: .option, 61: .option, 57: .capsLock,
    ]

    private func handle(_ e: NSEvent) -> NSEvent? {
        let code = e.keyCode
        if let cap = capturing, !cap.pad {
            var pressed = false
            if e.type == .keyDown { pressed = true }
            if e.type == .flagsChanged, let f = Self.modifierFlag[code], e.modifierFlags.contains(f) { pressed = true }
            guard pressed else { return nil }
            if code == 53 { capturing = nil; return nil } // Esc cancela
            assignKey(cap.button, code, chars: e.type == .keyDown ? e.charactersIgnoringModifiers : nil)
            return nil
        }
        if capturing != nil, e.type == .keyDown, code == 53 { capturing = nil; return nil }
        if e.type == .keyDown, code == 53, !e.modifierFlags.contains(.command) {
            if e.isARepeat { return nil }
            return (onEscape?() ?? false) ? nil : e
        }
        guard gameActive else { return e }
        if e.modifierFlags.contains(.command) { return e }  // atalhos do menu continuam valendo
        switch e.type {
        case .keyDown:
            down.insert(code)
        case .keyUp:
            down.remove(code)
        case .flagsChanged:
            if let f = Self.modifierFlag[code] {
                if e.modifierFlags.contains(f) { down.insert(code) } else { down.remove(code) }
            }
            return e
        default: break
        }
        update()
        return nil
    }

    private func assignKey(_ b: NesButton, _ code: UInt16, chars: String?) {
        // a mesma tecla não fica em dois botões: troca de lugar
        if let other = keys.first(where: { $0.value == code && $0.key != b })?.key, let old = keys[b] {
            keys[other] = old; keyNames[other] = keyNames[b]
        }
        keys[b] = code
        var n = Self.name(of: code)
        if n.hasPrefix("#"), let c = chars, !c.isEmpty, c.unicodeScalars.allSatisfy({ !CharacterSet.controlCharacters.contains($0) }) { n = c.uppercased() }
        keyNames[b] = n
        capturing = nil
        save()
    }

    static func name(of code: UInt16) -> String {
        let t: [UInt16: String] = [
            123: "←", 124: "→", 125: "↓", 126: "↑", 36: "Return", 76: "Enter", 48: "Tab", 49: L("Espaço", "Space"),
            51: "Delete", 117: "Del ⌦", 56: L("Shift esq.", "Left Shift"), 60: L("Shift dir.", "Right Shift"),
            59: "Control", 62: L("Control dir.", "Right Control"), 58: "Option", 61: L("Option dir.", "Right Option"),
            57: "Caps Lock", 115: "Home", 119: "End", 116: "Page Up", 121: "Page Down",
            0: "A", 1: "S", 2: "D", 3: "F", 4: "H", 5: "G", 6: "Z", 7: "X", 8: "C", 9: "V", 11: "B", 12: "Q", 13: "W",
            14: "E", 15: "R", 16: "Y", 17: "T", 18: "1", 19: "2", 20: "3", 21: "4", 22: "6", 23: "5", 24: "=", 25: "9",
            26: "7", 27: "-", 28: "8", 29: "0", 30: "]", 31: "O", 32: "U", 33: "[", 34: "I", 35: "P", 37: "L", 38: "J",
            39: "'", 40: "K", 41: "Ç", 42: "\\", 43: ",", 44: ";", 45: "N", 46: "M", 47: ".", 50: "`",
            82: "Num 0", 83: "Num 1", 84: "Num 2", 85: "Num 3", 86: "Num 4", 87: "Num 5", 88: "Num 6", 89: "Num 7",
            91: "Num 8", 92: "Num 9", 65: "Num .", 67: "Num *", 69: "Num +", 78: "Num -", 75: "Num /",
        ]
        return t[code] ?? "#\(code)"
    }

    // MARK: controle
    func refreshController() {
        let gc = GCController.controllers()
        let names = (gc.compactMap { $0.vendorName } + HIDPads.shared.pads.values.map { $0.name })
        let had = controllerName != nil
        controllerName = names.isEmpty ? nil : names.joined(separator: " + ")
        // ligou um controle com um menu aberto: já mostra o item marcado
        if !had && controllerName != nil { DispatchQueue.main.async { if !self.gameActive { PadNav.shared.reveal() } } }
    }

    /// o que mostrar na coluna do controle: genérico quando só há controle genérico ligado
    var showsHID: Bool { GCController.controllers().isEmpty && HIDPads.shared.connected }

    func padLabel(_ b: NesButton) -> String {
        if showsHID { return padHID[b].map { L("Botão \($0)", "Button \($0)") } ?? "—" }
        return padButtonName(pad[b])
    }

    var navOkName: String { showsHID ? padLabel(.a) : padButtonName(GCInputButtonA) }
    var navBackName: String { showsHID ? padLabel(.b) : padButtonName(GCInputButtonB) }

    func padButtonName(_ alias: String?) -> String {
        guard let alias else { return "—" }
        if let c = GCController.controllers().first, let el = c.physicalInputProfile.buttons[alias] {
            if let s = el.unmappedLocalizedName ?? el.localizedName { return s }
        }
        let friendly: [String: String] = [
            GCInputButtonA: "A / ✕", GCInputButtonB: "B / ○", GCInputButtonX: "X / □", GCInputButtonY: "Y / △",
            GCInputButtonMenu: "Menu / Options", GCInputButtonOptions: "View / Share",
            GCInputLeftShoulder: "LB / L1", GCInputRightShoulder: "RB / R1",
            GCInputLeftTrigger: "LT / L2", GCInputRightTrigger: "RT / R2",
        ]
        return friendly[alias] ?? alias
    }

    private func isDirectional(_ alias: String) -> Bool {
        let l = alias.lowercased()
        return l.contains("direction pad") || (l.contains("thumbstick") && !l.contains("button"))
            || l.hasSuffix(" up") || l.hasSuffix(" down") || l.hasSuffix(" left") || l.hasSuffix(" right")
    }

    private func pressedPadButtons() -> Set<String> {
        var s = Set<String>()
        for c in GCController.controllers() {
            for (alias, el) in c.physicalInputProfile.buttons where el.isPressed && !isDirectional(alias) { s.insert(alias) }
        }
        return s
    }

    /// chamado a cada quadro de tela (thread principal)
    func pollPad() {
        let pressed = pressedPadButtons()
        if let cap = capturing, cap.pad {
            if let new = pressed.subtracting(captureBaseline).first {
                if let other = pad.first(where: { $0.value == new && $0.key != cap.button })?.key, let old = pad[cap.button] {
                    pad[other] = old
                }
                pad[cap.button] = new
                capturing = nil
                save()
            }
            captureBaseline.formIntersection(pressed)
            let hp = HIDPads.shared.pressedButtons
            if capturing != nil, let n = hp.subtracting(captureBaselineHID).min() {
                if let other = padHID.first(where: { $0.value == n && $0.key != cap.button })?.key, let old = padHID[cap.button] {
                    padHID[other] = old
                }
                padHID[cap.button] = n
                capturing = nil
                save()
            }
            captureBaselineHID.formIntersection(hp)
        }
        var bits: UInt16 = 0
        for c in GCController.controllers() {
            let prof = c.physicalInputProfile
            var x: Float = 0, y: Float = 0
            for name in [GCInputDirectionPad, GCInputLeftThumbstick] {
                if let d = prof.dpads[name] {
                    if abs(d.xAxis.value) > abs(x) { x = d.xAxis.value }
                    if abs(d.yAxis.value) > abs(y) { y = d.yAxis.value }
                }
            }
            if y > 0.5 { bits |= 1 << NesButton.up.retroId }
            if y < -0.5 { bits |= 1 << NesButton.down.retroId }
            if x < -0.5 { bits |= 1 << NesButton.left.retroId }
            if x > 0.5 { bits |= 1 << NesButton.right.retroId }
            for (b, alias) in pad where prof.buttons[alias]?.isPressed == true { bits |= 1 << b.retroId }
            if prof.buttons[GCInputButtonA]?.isPressed == true { bits |= PadNav.ok }
            if prof.buttons[GCInputButtonB]?.isPressed == true { bits |= PadNav.back }
        }
        let hid = HIDPads.shared
        if hid.connected {
            let (u, d, l, r) = hid.directions
            if u { bits |= 1 << NesButton.up.retroId }
            if d { bits |= 1 << NesButton.down.retroId }
            if l { bits |= 1 << NesButton.left.retroId }
            if r { bits |= 1 << NesButton.right.retroId }
            let hp = hid.pressedButtons
            for (b, n) in padHID where hp.contains(n) {
                bits |= 1 << b.retroId
                // no genérico vale o que está configurado: A confirma, B volta
                if b == .a { bits |= PadNav.ok }
                if b == .b { bits |= PadNav.back }
            }
        }
        bits |= NavTest.bits
        if let cap = capturing, !cap.pad, bits & PadNav.back != 0, navPrev & PadNav.back == 0 { capturing = nil }   // desiste sem precisar do Esc
        navPrev = bits
        PadNav.shared.tick(bits, blocked: gameActive || !(NSApp.isActive || NavTest.on) || NSApp.modalWindow != nil, capturing: capturing != nil)
        bits &= 0x0FFF
        // o botão que fechou o menu só volta a valer no jogo depois de solto
        if capturing != nil || !gameActive { bits = 0; waitRelease = true }
        else if waitRelease { if bits == 0 { waitRelease = false } else { bits = 0 } }
        if bits != padBits { padBits = bits; update() }
    }

    private func update() {
        var m: UInt16 = padBits
        if gameActive {
            for (b, c) in keys where down.contains(c) { m |= 1 << b.retroId }
        }
        // sem cima+baixo ou esquerda+direita juntos (o jogo original não espera isso)
        if m & (1 << 4) != 0 && m & (1 << 5) != 0 { m &= ~UInt16(3 << 4) }
        if m & (1 << 6) != 0 && m & (1 << 7) != 0 { m &= ~UInt16(3 << 6) }
        os_unfair_lock_lock(&lock); _mask = m; os_unfair_lock_unlock(&lock)
    }

    func releaseAll() { down.removeAll(); padBits = 0; update() }
}

func L(_ pt: String, _ en: String) -> String {
    (Locale.preferredLanguages.first ?? "pt").hasPrefix("pt") ? pt : en
}
