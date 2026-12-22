import Foundation

// A ROM original nunca vem com o app: a pessoa escolhe a dela, o app confere o CRC
// e aplica o patch BPS embutido. A ROM pronta fica só no Mac dela.

enum RomError: LocalizedError {
    case unreadable, notNes, wrong(String), patchBroken

    var errorDescription: String? {
        switch self {
        case .unreadable: return L("Não consegui ler esse arquivo.", "Couldn't read that file.")
        case .notNes: return L("Esse arquivo não é uma ROM de NES (.nes).", "That file is not an NES ROM (.nes).")
        case .wrong(let crc): return L("Essa não é a ROM certa (CRC32 \(crc)). O jogo precisa de \(Rom.expectedName), CRC32 \(Rom.expectedCRCText).",
                                       "Wrong ROM (CRC32 \(crc)). The game needs \(Rom.expectedName), CRC32 \(Rom.expectedCRCText).")
        case .patchBroken: return L("O patch do jogo dentro do app está danificado. Baixe o app de novo.",
                                    "The game patch inside the app is damaged. Download the app again.")
        }
    }
}

enum Rom {
    static let expectedName = "Castlevania III - Dracula's Curse (USA)"
    static let expectedCRC: UInt32 = 0xED24_65BE          // sem o cabeçalho de 16 bytes
    static let expectedCRCText = "ED2465BE"
    static let bodySize = 393_216
    static let header: [UInt8] = [0x4E, 0x45, 0x53, 0x1A, 0x10, 0x10, 0x50, 0, 0, 0, 0, 0, 0, 0, 0, 0]

    static var dataDir: URL = {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("The Prophecy of Blood", isDirectory: true)
        try? FileManager.default.createDirectory(at: base, withIntermediateDirectories: true)
        return base
    }()
    static var originalURL: URL { dataDir.appendingPathComponent("original.nes") }
    static var gameURL: URL { dataDir.appendingPathComponent("The Prophecy of Blood.nes") }
    static var saveURL: URL { dataDir.appendingPathComponent("The Prophecy of Blood.srm") }

    static func crc(_ d: Data) -> UInt32 {
        d.withUnsafeBytes { UInt32(crc32(0, $0.bindMemory(to: UInt8.self).baseAddress, uInt($0.count))) }
    }

    static var patch: Data? { Bundle.main.url(forResource: "hack", withExtension: "bps").flatMap { try? Data(contentsOf: $0) } }

    /// CRC do jogo pronto que este app gera (gravado no fim do patch)
    static var targetCRC: UInt32? {
        guard let p = patch, p.count > 12 else { return nil }
        return p.subdata(in: p.count - 8 ..< p.count - 4).withUnsafeBytes { $0.loadUnaligned(as: UInt32.self) }
    }

    /// Já tem o jogo pronto e atualizado? Se o app foi atualizado, refaz a partir da ROM guardada.
    static func ensureReady() -> Bool {
        guard let want = targetCRC else { return false }
        if let g = try? Data(contentsOf: gameURL), crc(g) == want { return true }
        guard let o = try? Data(contentsOf: originalURL) else { return false }
        return (try? install(romData: o)) != nil
    }

    static func extractFromZip(_ url: URL) throws -> Data {
        func run(_ args: [String]) throws -> Data {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/usr/bin/unzip")
            p.arguments = args
            let out = Pipe(); p.standardOutput = out; p.standardError = Pipe()
            try p.run()
            let d = out.fileHandleForReading.readDataToEndOfFile()
            p.waitUntilExit()
            return d
        }
        let list = String(decoding: try run(["-Z1", url.path]), as: UTF8.self).split(separator: "\n").map(String.init)
        guard let nes = list.first(where: { $0.lowercased().hasSuffix(".nes") }) else { throw RomError.notNes }
        return try run(["-p", url.path, nes])
    }

    /// Confere a ROM escolhida, aplica o patch e guarda tudo na pasta do app.
    @discardableResult
    static func install(from url: URL) throws -> URL {
        var d: Data
        do {
            d = try Data(contentsOf: url)
            if d.prefix(2) == Data([0x50, 0x4B]) { d = try extractFromZip(url) }
        } catch let e as RomError { throw e } catch { throw RomError.unreadable }
        return try install(romData: d)
    }

    @discardableResult
    static func install(romData d: Data) throws -> URL {
        var body = d
        if d.prefix(4) == Data([0x4E, 0x45, 0x53, 0x1A]) { body = d.subdata(in: 16 ..< d.count) }
        guard body.count >= 1024 else { throw RomError.notNes }
        let c = crc(body)
        guard body.count == bodySize, c == expectedCRC else { throw RomError.wrong(String(format: "%08X", c)) }
        let source = Data(header) + body
        guard let p = patch, let out = try? BPS.apply(p, to: source) else { throw RomError.patchBroken }
        try source.write(to: originalURL, options: .atomic)
        try out.write(to: gameURL, options: .atomic)
        MenuMusic.shared.invalidate()      // a música do menu é regravada desta ROM
        MenuMusic.shared.ensureRecorded()
        return gameURL
    }
}

enum BPS {
    struct Bad: Error {}

    static func apply(_ patch: Data, to source: Data) throws -> Data {
        let p = [UInt8](patch), src = [UInt8](source)
        guard p.count > 16, p[0] == 0x42, p[1] == 0x50, p[2] == 0x53, p[3] == 0x31 else { throw Bad() }
        let body = Data(p[0 ..< p.count - 4])
        let crcAt = { (i: Int) -> UInt32 in UInt32(p[i]) | UInt32(p[i + 1]) << 8 | UInt32(p[i + 2]) << 16 | UInt32(p[i + 3]) << 24 }
        guard Rom.crc(body) == crcAt(p.count - 4), Rom.crc(source) == crcAt(p.count - 12) else { throw Bad() }

        var i = 4
        func num() throws -> Int {
            var d = 0, s = 1
            while true {
                guard i < p.count else { throw Bad() }
                let x = Int(p[i]); i += 1
                d += (x & 0x7F) * s
                if x & 0x80 != 0 { return d }
                s <<= 7; d += s
            }
        }
        let ss = try num(), ts = try num(), ms = try num()
        guard ss == src.count else { throw Bad() }
        i += ms
        var out = [UInt8](); out.reserveCapacity(ts)
        var sr = 0, tr = 0
        let end = p.count - 12
        while i < end {
            let d = try num(), n = (d >> 2) + 1
            switch d & 3 {
            case 0:
                guard out.count + n <= src.count else { throw Bad() }
                out.append(contentsOf: src[out.count ..< out.count + n])
            case 1:
                guard i + n <= end else { throw Bad() }
                out.append(contentsOf: p[i ..< i + n]); i += n
            case 2:
                let o = try num(); sr += (o & 1 != 0) ? -(o >> 1) : (o >> 1)
                guard sr >= 0, sr + n <= src.count else { throw Bad() }
                out.append(contentsOf: src[sr ..< sr + n]); sr += n
            default:
                let o = try num(); tr += (o & 1 != 0) ? -(o >> 1) : (o >> 1)
                guard tr >= 0 else { throw Bad() }
                for _ in 0 ..< n { out.append(out[tr]); tr += 1 }
            }
        }
        let result = Data(out)
        guard out.count == ts, Rom.crc(result) == crcAt(p.count - 8) else { throw Bad() }
        return result
    }
}
