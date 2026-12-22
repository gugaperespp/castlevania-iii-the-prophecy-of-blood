import Foundation
import AVFoundation

// Hospeda o núcleo libretro (Nestopia) carregado do bundle. Sem save states de propósito:
// só a SRAM do cartucho (os slots do próprio jogo) é gravada, automaticamente.

final class FrameStore {
    private var lock = os_unfair_lock()
    private(set) var pixels = [UInt32](repeating: 0, count: 256 * 240)
    private(set) var width = 256
    private(set) var height = 240
    private(set) var seq: UInt64 = 0

    func write(_ data: UnsafeRawPointer, _ w: Int, _ h: Int, _ pitch: Int, rgb565: Bool) {
        os_unfair_lock_lock(&lock)
        if pixels.count != w * h { pixels = [UInt32](repeating: 0, count: w * h) }
        width = w; height = h
        pixels.withUnsafeMutableBufferPointer { dst in
            for y in 0..<h {
                let row = data.advanced(by: y * pitch)
                if rgb565 {
                    let s = row.assumingMemoryBound(to: UInt16.self)
                    for x in 0..<w {
                        let p = UInt32(s[x])
                        let r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31
                        dst[y * w + x] = 0xFF00_0000 | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2)
                    }
                } else {
                    memcpy(dst.baseAddress! + y * w, row, w * 4)
                }
            }
        }
        seq &+= 1
        os_unfair_lock_unlock(&lock)
    }

    func read(_ body: (UnsafeRawPointer, Int, Int, UInt64) -> Void) {
        os_unfair_lock_lock(&lock)
        pixels.withUnsafeBytes { body($0.baseAddress!, width, height, seq) }
        os_unfair_lock_unlock(&lock)
    }
}

final class AudioRing {
    private var lock = os_unfair_lock()
    private var buf: [Float]
    private var r = 0, w = 0, n = 0
    init(capacity: Int) { buf = [Float](repeating: 0, count: capacity) }

    var count: Int { os_unfair_lock_lock(&lock); defer { os_unfair_lock_unlock(&lock) }; return n }

    func push(_ s: UnsafePointer<Int16>, _ count: Int) {
        os_unfair_lock_lock(&lock)
        for i in 0..<count {
            if n == buf.count { r = (r + 1) % buf.count; n -= 1 }
            buf[w] = Float(s[i]) / 32768.0
            w = (w + 1) % buf.count; n += 1
        }
        os_unfair_lock_unlock(&lock)
    }

    // lê pares L/R; falta de amostra vira silêncio
    func pull(_ l: UnsafeMutablePointer<Float>, _ rr: UnsafeMutablePointer<Float>, _ frames: Int) {
        os_unfair_lock_lock(&lock)
        for i in 0..<frames {
            if n >= 2 {
                l[i] = buf[r]; r = (r + 1) % buf.count
                rr[i] = buf[r]; r = (r + 1) % buf.count
                n -= 2
            } else { l[i] = 0; rr[i] = 0 }
        }
        os_unfair_lock_unlock(&lock)
    }

    func clear() { os_unfair_lock_lock(&lock); r = 0; w = 0; n = 0; os_unfair_lock_unlock(&lock) }
}

// callbacks C -> instância
private func cbEnv(_ cmd: UInt32, _ data: UnsafeMutableRawPointer?) -> Bool { Emulator.shared.environment(cmd, data) }
private func cbVideo(_ data: UnsafeRawPointer?, _ w: UInt32, _ h: UInt32, _ pitch: Int) {
    guard let data else { return }
    Emulator.shared.frame.write(data, Int(w), Int(h), pitch, rgb565: Emulator.shared.rgb565)
}
private func cbSample(_ l: Int16, _ r: Int16) { var a = [l, r]; Emulator.shared.audio.push(&a, 2) }
private func cbBatch(_ data: UnsafePointer<Int16>?, _ frames: Int) -> Int {
    if let data { Emulator.shared.audio.push(data, frames * 2) }
    return frames
}
private func cbPoll() {}
private func cbState(_ port: UInt32, _ device: UInt32, _ index: UInt32, _ id: UInt32) -> Int16 {
    guard port == 0, device == 1 else { return 0 }
    let m = InputManager.shared.mask
    if id == 256 { return Int16(truncatingIfNeeded: m) }
    return Int16((m >> UInt16(id)) & 1)
}

final class Emulator {
    static let shared = Emulator()

    let frame = FrameStore()
    let audio = AudioRing(capacity: 48000)
    var rgb565 = false

    private var handle: UnsafeMutableRawPointer?
    private var fRun: (@convention(c) () -> Void)!
    private var fReset: (@convention(c) () -> Void)!
    private var fMemData: (@convention(c) (UInt32) -> UnsafeMutableRawPointer?)!
    private var fMemSize: (@convention(c) (UInt32) -> Int)!

    private var dirC: UnsafeMutablePointer<CChar>?
    private var optionC: [String: UnsafeMutablePointer<CChar>] = [:]
    private var romBytes: UnsafeMutableRawPointer?
    private var romPathC: UnsafeMutablePointer<CChar>?

    private(set) var loaded = false
    private var thread: Thread?
    private var running = false
    var paused = true
    private var resetRequested = false
    private var lastSram = Data()
    private var savePath: URL!

    private let engine = AVAudioEngine()
    private var sampleRate = 48000.0
    private var fps = 60.0988

    var volume: Float = 0.8 { didSet { engine.mainMixerNode.outputVolume = volume } }

    // opções do núcleo: as 240 linhas inteiras (os livros e falas do hack usam a primeira fileira)
    private let options = [
        "nestopia_overscan_v_top": "0",
        "nestopia_overscan_v_bottom": "0",
        "nestopia_overscan_h_left": "0",
        "nestopia_overscan_h_right": "0",
        "nestopia_nospritelimit": "disabled",
        "nestopia_audio_filter": "disabled",
        "nestopia_ram_power_state": "0x00",
    ]

    func environment(_ cmd: UInt32, _ data: UnsafeMutableRawPointer?) -> Bool {
        switch cmd {
        case 3: // GET_CAN_DUPE
            data?.storeBytes(of: true, as: Bool.self); return true
        case 9, 31: // GET_SYSTEM_DIRECTORY / GET_SAVE_DIRECTORY
            data?.storeBytes(of: UnsafePointer(dirC), as: UnsafePointer<CChar>?.self); return true
        case 10: // SET_PIXEL_FORMAT
            guard let v = data?.load(as: UInt32.self) else { return false }
            if v == 1 { rgb565 = false; return true }
            if v == 2 { rgb565 = true; return true }
            return false
        case 15: // GET_VARIABLE
            guard let p = data?.assumingMemoryBound(to: retro_variable.self), let k = p.pointee.key else { return false }
            let key = String(cString: k)
            if let c = optionC[key] { p.pointee.value = UnsafePointer(c); return true }
            p.pointee.value = nil
            return false
        case 17: // GET_VARIABLE_UPDATE
            data?.storeBytes(of: false, as: Bool.self); return true
        default:
            return false
        }
    }

    private func sym<T>(_ name: String) -> T {
        guard let p = dlsym(handle, name) else { fatalError("núcleo sem \(name)") }
        return unsafeBitCast(p, to: T.self)
    }

    /// Carrega o núcleo e a ROM. Chamado uma única vez por execução do app.
    func start(rom: URL, saveFile: URL, dataDir: URL) throws {
        guard !loaded else { return }
        let lib = Bundle.main.privateFrameworksURL!.appendingPathComponent("nestopia_libretro.dylib")
        guard let h = dlopen(lib.path, RTLD_NOW | RTLD_LOCAL) else {
            throw NSError(domain: "Prophecy", code: 1, userInfo: [NSLocalizedDescriptionKey: String(cString: dlerror())])
        }
        handle = h
        dirC = strdup(dataDir.path)
        for (k, v) in options { optionC[k] = strdup(v) }

        let setEnv: @convention(c) (retro_environment_t?) -> Void = sym("retro_set_environment")
        let setVideo: @convention(c) (retro_video_refresh_t?) -> Void = sym("retro_set_video_refresh")
        let setSample: @convention(c) (retro_audio_sample_t?) -> Void = sym("retro_set_audio_sample")
        let setBatch: @convention(c) (retro_audio_sample_batch_t?) -> Void = sym("retro_set_audio_sample_batch")
        let setPoll: @convention(c) (retro_input_poll_t?) -> Void = sym("retro_set_input_poll")
        let setState: @convention(c) (retro_input_state_t?) -> Void = sym("retro_set_input_state")
        let fInit: @convention(c) () -> Void = sym("retro_init")
        let fLoad: @convention(c) (UnsafePointer<retro_game_info>?) -> Bool = sym("retro_load_game")
        let fAV: @convention(c) (UnsafeMutablePointer<retro_system_av_info>?) -> Void = sym("retro_get_system_av_info")
        fRun = sym("retro_run"); fReset = sym("retro_reset")
        fMemData = sym("retro_get_memory_data"); fMemSize = sym("retro_get_memory_size")

        setEnv(cbEnv)
        fInit()
        setVideo(cbVideo); setSample(cbSample); setBatch(cbBatch); setPoll(cbPoll); setState(cbState)

        let data = try Data(contentsOf: rom)
        romBytes = UnsafeMutableRawPointer.allocate(byteCount: data.count, alignment: 16)
        data.copyBytes(to: romBytes!.assumingMemoryBound(to: UInt8.self), count: data.count)
        romPathC = strdup(rom.path)
        var info = retro_game_info(path: romPathC, data: romBytes, size: data.count, meta: nil)
        guard fLoad(&info) else {
            throw NSError(domain: "Prophecy", code: 2, userInfo: [NSLocalizedDescriptionKey: "O emulador recusou a ROM."])
        }
        var av = retro_system_av_info()
        fAV(&av)
        if av.timing.sample_rate > 0 { sampleRate = av.timing.sample_rate }
        if av.timing.fps > 0 { fps = av.timing.fps }

        savePath = saveFile
        if let mem = fMemData(0), fMemSize(0) > 0, let saved = try? Data(contentsOf: saveFile) {
            let n = min(saved.count, fMemSize(0))
            saved.copyBytes(to: mem.assumingMemoryBound(to: UInt8.self), count: n)
            lastSram = saved
        }
        startAudio()
        loaded = true
        running = true
        let t = Thread { [weak self] in self?.loop() }
        t.qualityOfService = .userInteractive
        t.name = "emulador"
        thread = t
        t.start()
    }

    private func startAudio() {
        guard let fmt = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2) else { return }
        let ring = audio
        let node = AVAudioSourceNode(format: fmt) { _, _, frames, abl -> OSStatus in
            let list = UnsafeMutableAudioBufferListPointer(abl)
            guard list.count >= 2,
                  let l = list[0].mData?.assumingMemoryBound(to: Float.self),
                  let r = list[1].mData?.assumingMemoryBound(to: Float.self) else { return noErr }
            ring.pull(l, r, Int(frames))
            return noErr
        }
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: fmt)
        engine.mainMixerNode.outputVolume = volume
        try? engine.start()
    }

    private func loop() {
        let target = Int(sampleRate / fps) * 2 * 3   // ~3 quadros de som na fila
        let frameTime = 1.0 / fps
        var next = CFAbsoluteTimeGetCurrent()
        var frames = 0
        while running {
            if resetRequested { resetRequested = false; fReset(); audio.clear() }
            if paused { Thread.sleep(forTimeInterval: 0.01); next = CFAbsoluteTimeGetCurrent(); continue }
            if engine.isRunning {
                if audio.count < target { fRun(); frames += 1 } else { usleep(1000) }
            } else {
                let now = CFAbsoluteTimeGetCurrent()
                if now >= next { fRun(); frames += 1; next += frameTime; if now - next > 0.1 { next = now } }
                else { usleep(1000) }
            }
            if frames >= 60 { frames = 0; saveSram() }
        }
        saveSram()
    }

    /// grava a SRAM só quando mudou (arquivo .srm, compatível com outros emuladores)
    private func saveSram() {
        guard let mem = fMemData(0) else { return }
        let n = fMemSize(0)
        guard n > 0 else { return }
        let d = Data(bytes: mem, count: n)
        if d != lastSram {
            lastSram = d
            try? d.write(to: savePath, options: .atomic)
        }
    }

    func reset() { resetRequested = true }

    func shutdown() {
        guard loaded else { return }
        running = false
        // o laço grava a SRAM ao sair; espera um pouco por ele
        for _ in 0..<50 where thread?.isFinished == false { Thread.sleep(forTimeInterval: 0.01) }
        engine.stop()
    }
}
