import AVFoundation

// Música da tela inicial = o Epitaph do menu do jogo. Não vem no app: é gravada da ROM da pessoa
// pelo próprio app (Recorder, num processo à parte) e fica na pasta dele. Introdução uma vez, depois o laço.
final class MenuMusic {
    static let shared = MenuMusic()

    static var fileURL: URL { Rom.dataDir.appendingPathComponent("menu.wav") }

    private let engine = AVAudioEngine()
    private let node = AVAudioPlayerNode()
    private var intro: AVAudioPCMBuffer?
    private var loop: AVAudioPCMBuffer?
    private var wanted = false
    private var volume: Float = 0.8
    private var started = false   // já agendou introdução + laço
    private var generating = false

    private init() {
        engine.attach(node)
    }

    /// Lê o wav gravado (cabeçalho escrito pelo Recorder, com o bloco "loop").
    private func load() -> Bool {
        if loop != nil { return true }
        guard let d = try? Data(contentsOf: Self.fileURL), d.count > 64 else { return false }
        let b = [UInt8](d)
        func u32(_ i: Int) -> Int { Int(b[i]) | Int(b[i + 1]) << 8 | Int(b[i + 2]) << 16 | Int(b[i + 3]) << 24 }
        var i = 12, rate = 48000, loopAt = 0, dataAt = -1, dataLen = 0
        while i + 8 <= b.count {
            let id = String(bytes: b[i ..< i + 4], encoding: .ascii) ?? "", len = u32(i + 4)
            if id == "fmt " { rate = u32(i + 12) }
            if id == "loop" { loopAt = u32(i + 8) }
            if id == "data" { dataAt = i + 8; dataLen = len; break }
            i += 8 + len
        }
        guard dataAt > 0, let fmt = AVAudioFormat(standardFormatWithSampleRate: Double(rate), channels: 2) else { return false }
        let frames = min(dataLen, b.count - dataAt) / 4
        func buffer(_ from: Int, _ to: Int) -> AVAudioPCMBuffer? {
            guard to > from, let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: AVAudioFrameCount(to - from)) else { return nil }
            buf.frameLength = AVAudioFrameCount(to - from)
            let l = buf.floatChannelData![0], r = buf.floatChannelData![1]
            d.withUnsafeBytes { raw in
                let s = raw.baseAddress!.advanced(by: dataAt).assumingMemoryBound(to: Int16.self)
                for k in from ..< to {
                    l[k - from] = Float(s[2 * k]) / 32768
                    r[k - from] = Float(s[2 * k + 1]) / 32768
                }
            }
            return buf
        }
        intro = buffer(0, loopAt)
        loop = buffer(loopAt, frames)
        engine.connect(node, to: engine.mainMixerNode, format: fmt)
        return loop != nil
    }

    /// Grava a música da ROM instalada, se ainda não existe (processo à parte, alguns segundos).
    func ensureRecorded() {
        if FileManager.default.fileExists(atPath: Self.fileURL.path) || generating { return }
        guard FileManager.default.fileExists(atPath: Rom.gameURL.path), let exe = Bundle.main.executableURL else { return }
        generating = true
        let tmp = Rom.dataDir.appendingPathComponent("menu.tmp.wav")
        let p = Process()
        p.executableURL = exe
        p.arguments = ["--musica-gravar", Rom.gameURL.path, tmp.path]
        p.terminationHandler = { proc in
            DispatchQueue.main.async {
                self.generating = false
                if proc.terminationStatus == 0 {
                    try? FileManager.default.removeItem(at: Self.fileURL)
                    try? FileManager.default.moveItem(at: tmp, to: Self.fileURL)
                    if self.wanted { self.play(volume: Double(self.volume)) }
                }
            }
        }
        try? p.run()
    }

    /// Música nova quando a ROM do jogo muda (versão nova do app).
    func invalidate() {
        stop()
        intro = nil; loop = nil
        try? FileManager.default.removeItem(at: Self.fileURL)
    }

    func setVolume(_ v: Double) { volume = Float(v); node.volume = volume * 0.85 }

    func play(volume v: Double) {
        wanted = true
        setVolume(v)
        guard load() else { ensureRecorded(); return }
        if !engine.isRunning { try? engine.start() }
        if !started {
            if let i = intro { node.scheduleBuffer(i, at: nil, options: [], completionHandler: nil) }
            node.scheduleBuffer(loop!, at: nil, options: .loops, completionHandler: nil)
            started = true
        }
        if !node.isPlaying { node.play() }
    }

    func pause() {
        wanted = false
        if node.isPlaying { node.pause() }
    }

    func stop() {
        wanted = false
        node.stop()
        started = false
        engine.pause()
    }
}
