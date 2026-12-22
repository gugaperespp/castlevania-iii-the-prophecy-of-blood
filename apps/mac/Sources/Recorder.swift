import Foundation
import ImageIO
import UniformTypeIdentifiers
import AVFoundation

// Gravador sem tela: roda o núcleo num processo à parte, aperta os botões de um roteiro e
// grava o som. Assim a música do menu sai da ROM da própria pessoa e o app não leva áudio da Konami.
//   Prophecy --musica-analise <rom> <pasta> <roteiro> <quadros>   (desenvolvimento: wav + quadros em png)
//   Prophecy --musica-gravar  <rom> <saida.caf>                    (usa Resources/musica.json)

private var recSamples = [Int16]()
private var recFrame: (UnsafeRawPointer, Int, Int, Int)?
private var recPad: UInt16 = 0
private let recDir = strdup(NSTemporaryDirectory())

private func rEnv(_ cmd: UInt32, _ data: UnsafeMutableRawPointer?) -> Bool {
    switch cmd {
    case 3: data?.storeBytes(of: true, as: Bool.self); return true
    case 9, 31: data?.storeBytes(of: UnsafePointer(recDir), as: UnsafePointer<CChar>?.self); return true
    case 10: return data?.load(as: UInt32.self) == 1
    case 15:
        guard let p = data?.assumingMemoryBound(to: retro_variable.self), let k = p.pointee.key else { return false }
        let key = String(cString: k)
        let opts = ["nestopia_audio_filter": "disabled", "nestopia_ram_power_state": "0x00"]
        if let v = opts[key] { p.pointee.value = UnsafePointer(strdup(v)); return true }
        return false
    case 17: data?.storeBytes(of: false, as: Bool.self); return true
    default: return false
    }
}
private func rVideo(_ d: UnsafeRawPointer?, _ w: UInt32, _ h: UInt32, _ pitch: Int) {
    if let d { recFrame = (d, Int(w), Int(h), pitch) }
}
private func rSample(_ l: Int16, _ r: Int16) { recSamples.append(l); recSamples.append(r) }
private func rBatch(_ d: UnsafePointer<Int16>?, _ n: Int) -> Int {
    if let d { recSamples.append(contentsOf: UnsafeBufferPointer(start: d, count: n * 2)) }
    return n
}
private func rPoll() {}
private func rState(_ port: UInt32, _ dev: UInt32, _ idx: UInt32, _ id: UInt32) -> Int16 {
    guard port == 0, dev == 1 else { return 0 }
    if id == 256 { return Int16(recPad) }
    return Int16((recPad >> UInt16(id)) & 1)
}

struct MusicPlan: Codable {
    var script: [[Int]]        // [quadro, botões (bits libretro)] — botão solto 6 quadros depois
    var startSample: Int       // começo da introdução (pares estéreo, 48 kHz)
    var loopStart: Int         // onde o laço começa
    var loopEnd: Int           // onde o laço termina (volta para loopStart)
}

enum Recorder {
    /// Trata os argumentos de linha de comando; devolve true se rodou um modo do gravador.
    static func runIfRequested() -> Bool {
        let a = CommandLine.arguments
        guard a.count >= 2, a[1].hasPrefix("--musica-") else { return false }
        do {
            if a[1] == "--musica-analise", a.count >= 6 {
                let script = try JSONDecoder().decode([[Int]].self, from: Data(a[4].utf8))
                try analyse(rom: URL(fileURLWithPath: a[2]), dir: URL(fileURLWithPath: a[3]), script: script, frames: Int(a[5]) ?? 3000)
            } else if a[1] == "--musica-gravar", a.count >= 4 {
                try record(rom: URL(fileURLWithPath: a[2]), out: URL(fileURLWithPath: a[3]))
            }
            exit(0)
        } catch {
            FileHandle.standardError.write("\(error)\n".data(using: .utf8)!)
            exit(1)
        }
    }

    private static func boot(_ rom: URL) throws -> (run: () -> Void, rate: Double) {
        let fw = Bundle.main.privateFrameworksURL!.appendingPathComponent("nestopia_libretro.dylib")
        guard let h = dlopen(fw.path, RTLD_NOW | RTLD_LOCAL) else { throw NSError(domain: "rec", code: 1) }
        func sym<T>(_ n: String) -> T { unsafeBitCast(dlsym(h, n)!, to: T.self) }
        let setEnv: @convention(c) (retro_environment_t?) -> Void = sym("retro_set_environment")
        let setVideo: @convention(c) (retro_video_refresh_t?) -> Void = sym("retro_set_video_refresh")
        let setSample: @convention(c) (retro_audio_sample_t?) -> Void = sym("retro_set_audio_sample")
        let setBatch: @convention(c) (retro_audio_sample_batch_t?) -> Void = sym("retro_set_audio_sample_batch")
        let setPoll: @convention(c) (retro_input_poll_t?) -> Void = sym("retro_set_input_poll")
        let setState: @convention(c) (retro_input_state_t?) -> Void = sym("retro_set_input_state")
        let fInit: @convention(c) () -> Void = sym("retro_init")
        let fLoad: @convention(c) (UnsafePointer<retro_game_info>?) -> Bool = sym("retro_load_game")
        let fAV: @convention(c) (UnsafeMutablePointer<retro_system_av_info>?) -> Void = sym("retro_get_system_av_info")
        let fRun: @convention(c) () -> Void = sym("retro_run")
        setEnv(rEnv); fInit()
        setVideo(rVideo); setSample(rSample); setBatch(rBatch); setPoll(rPoll); setState(rState)
        let data = try Data(contentsOf: rom)
        let buf = UnsafeMutableRawPointer.allocate(byteCount: data.count, alignment: 16)
        data.copyBytes(to: buf.assumingMemoryBound(to: UInt8.self), count: data.count)
        var info = retro_game_info(path: strdup(rom.path), data: buf, size: data.count, meta: nil)
        guard fLoad(&info) else { throw NSError(domain: "rec", code: 2) }
        var av = retro_system_av_info(); fAV(&av)
        return ({ fRun() }, av.timing.sample_rate)
    }

    private static func runScript(_ run: () -> Void, _ script: [[Int]], frames: Int, each: ((Int) -> Void)? = nil) {
        for f in 0 ..< frames {
            recPad = 0
            for s in script where f >= s[0] && f < s[0] + 6 { recPad |= UInt16(s[1]) }
            run()
            each?(f)
        }
    }

    static func analyse(rom: URL, dir: URL, script: [[Int]], frames: Int) throws {
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let (run, rate) = try boot(rom)
        var marks = ""
        runScript(run, script, frames: frames) { f in
            marks += "\(f) \(recSamples.count / 2)\n"
            if f % 60 == 0, let fr = recFrame { savePNG(fr, dir.appendingPathComponent(String(format: "q%05d.png", f))) }
        }
        try marks.write(to: dir.appendingPathComponent("quadros.txt"), atomically: true, encoding: .utf8)
        try writeWAV(recSamples[...], rate: Int(rate), to: dir.appendingPathComponent("som.wav"))
        print("ok \(rate) Hz, \(recSamples.count / 2) amostras")
    }

    static func record(rom: URL, out: URL) throws {
        guard let u = Bundle.main.url(forResource: "musica", withExtension: "json") else { throw NSError(domain: "rec", code: 3) }
        let plan = try JSONDecoder().decode(MusicPlan.self, from: Data(contentsOf: u))
        let (run, rate) = try boot(rom)
        let need = plan.loopEnd + 4096
        var f = 0
        while recSamples.count / 2 < need && f < 60 * 60 * 10 {
            recPad = 0
            for s in plan.script where f >= s[0] && f < s[0] + 6 { recPad |= UInt16(s[1]) }
            run(); f += 1
        }
        // introdução + um laço; o player do app repete só o trecho do laço
        let intro = Array(recSamples[(plan.startSample * 2) ..< (plan.loopStart * 2)])
        var loop = Array(recSamples[(plan.loopStart * 2) ..< (plan.loopEnd * 2)])
        // emenda sem estalo: 10 ms do começo do próximo laço misturados no fim
        let x = Int(rate / 100)
        for i in 0 ..< x {
            let t = Double(i) / Double(x)
            for c in 0 ..< 2 {
                let a = Double(loop[loop.count - 2 * x + 2 * i + c]), b = Double(recSamples[(plan.loopEnd - x + i) * 2 + c])
                _ = b
                let next = Double(recSamples[(plan.loopStart - x + i) * 2 + c])
                loop[loop.count - 2 * x + 2 * i + c] = Int16(clamping: Int(a * (1 - t) + next * t))
            }
        }
        try writeWAV((intro + loop)[...], rate: Int(rate), to: out, loopAt: intro.count / 2)
    }

    static func writeWAV(_ s: ArraySlice<Int16>, rate: Int, to url: URL, loopAt: Int? = nil) throws {
        var d = Data()
        func u32(_ v: Int) { var x = UInt32(v).littleEndian; d.append(Data(bytes: &x, count: 4)) }
        func u16(_ v: Int) { var x = UInt16(v).littleEndian; d.append(Data(bytes: &x, count: 2)) }
        let bytes = s.count * 2
        d.append("RIFF".data(using: .ascii)!); u32(36 + bytes + (loopAt != nil ? 12 : 0))
        d.append("WAVEfmt ".data(using: .ascii)!); u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16)
        if let l = loopAt { d.append("loop".data(using: .ascii)!); u32(4); u32(l) }   // ponto do laço (lido pelo app)
        d.append("data".data(using: .ascii)!); u32(bytes)
        s.withUnsafeBufferPointer { d.append(UnsafeBufferPointer(start: UnsafeRawPointer($0.baseAddress!).assumingMemoryBound(to: UInt8.self), count: bytes)) }
        try d.write(to: url)
    }

    private static func savePNG(_ fr: (UnsafeRawPointer, Int, Int, Int), _ url: URL) {
        let (p, w, h, pitch) = fr
        guard let ctx = CGContext(data: UnsafeMutableRawPointer(mutating: p), width: w, height: h, bitsPerComponent: 8, bytesPerRow: pitch,
                                  space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
              let img = ctx.makeImage(),
              let dst = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil) else { return }
        CGImageDestinationAddImage(dst, img, nil)
        CGImageDestinationFinalize(dst)
    }
}
