import MetalKit
import SwiftUI

enum VideoFilter: Int, CaseIterable, Identifiable {
    case sharp, smooth, scanlines, crt
    var id: Int { rawValue }
    var title: String {
        switch self {
        case .sharp: return L("Nítido", "Sharp")
        case .smooth: return L("Suavizado", "Smooth")
        case .scanlines: return "Scanlines"
        case .crt: return "CRT"
        }
    }
    var detail: String {
        switch self {
        case .sharp: return L("Pixels limpos, do jeito que o jogo foi desenhado", "Clean pixels, as the game was drawn")
        case .smooth: return L("Bordas suaves, sem serrilhado", "Soft edges, no jaggies")
        case .scanlines: return L("Linhas escuras entre as linhas do quadro", "Dark gaps between the picture lines")
        case .crt: return L("Tela de tubo: curvatura leve, máscara e brilho", "Tube TV: slight curve, mask and glow")
        }
    }
}

final class Settings: ObservableObject {
    static let shared = Settings()
    @Published var filter: VideoFilter { didSet { UserDefaults.standard.set(filter.rawValue, forKey: "filter") } }
    @Published var integerScale: Bool { didSet { UserDefaults.standard.set(integerScale, forKey: "integerScale") } }
    @Published var tvAspect: Bool { didSet { UserDefaults.standard.set(tvAspect, forKey: "tvAspect") } }
    @Published var volume: Double { didSet { UserDefaults.standard.set(volume, forKey: "volume"); Emulator.shared.volume = Float(volume); MenuMusic.shared.setVolume(volume) } }

    private init() {
        let d = UserDefaults.standard
        d.register(defaults: ["filter": VideoFilter.sharp.rawValue, "integerScale": false, "tvAspect": true, "volume": 0.8])
        filter = VideoFilter(rawValue: d.integer(forKey: "filter")) ?? .sharp
        integerScale = d.bool(forKey: "integerScale")
        tvAspect = d.bool(forKey: "tvAspect")
        volume = d.double(forKey: "volume")
        Emulator.shared.volume = Float(volume)
    }
}

private let shaderSource = """
#include <metal_stdlib>
using namespace metal;
struct VOut { float4 pos [[position]]; float2 uv; };
struct U { float2 texSize; float2 outSize; int mode; };

vertex VOut vmain(uint vid [[vertex_id]]) {
    float2 p[4] = { float2(-1,-1), float2(1,-1), float2(-1,1), float2(1,1) };
    VOut o; o.pos = float4(p[vid], 0, 1);
    o.uv = float2((p[vid].x + 1) * 0.5, (1 - p[vid].y) * 0.5);
    return o;
}

// "sharp bilinear": pixels do mesmo tamanho mesmo em escala quebrada, sem borrão
static float3 sharp(texture2d<float> t, sampler s, float2 uv, float2 ts, float2 os) {
    float2 texel = uv * ts;
    float2 scale = max(os / ts, float2(1.0));
    float2 fl = floor(texel);
    float2 fr = fract(texel) - 0.5;
    float2 rr = 0.5 - 0.5 / scale;
    float2 f = (fr - clamp(fr, -rr, rr)) * scale + 0.5;
    return t.sample(s, (fl + f) / ts).rgb;
}

fragment float4 fmain(VOut in [[stage_in]], texture2d<float> t [[texture(0)]],
                      sampler s [[sampler(0)]], constant U& u [[buffer(0)]]) {
    float2 uv = in.uv, ts = u.texSize, os = u.outSize;
    if (u.mode == 1) return float4(t.sample(s, uv).rgb, 1);
    if (u.mode == 0) return float4(sharp(t, s, uv, ts, os), 1);
    if (u.mode == 2) {
        float3 c = sharp(t, s, uv, ts, os);
        float y = fract(uv.y * ts.y);
        float scan = 0.5 + 0.5 * sin(3.14159265 * y);
        return float4(min(c * mix(0.45, 1.18, scan), 1.0), 1);
    }
    // CRT
    float2 cc = uv * 2 - 1;
    cc *= 1.0 + float2(cc.y * cc.y, cc.x * cc.x) * float2(0.030, 0.042);
    float2 cuv = cc * 0.5 + 0.5;
    if (any(cuv < 0.0) || any(cuv > 1.0)) return float4(0, 0, 0, 1);
    float2 texel = cuv * ts;
    float ty = (floor(texel.y) + 0.5) / ts.y;
    float dx = 0.35 / ts.x;
    float3 c = t.sample(s, float2(cuv.x, ty)).rgb * 0.6
             + t.sample(s, float2(cuv.x - dx, ty)).rgb * 0.2
             + t.sample(s, float2(cuv.x + dx, ty)).rgb * 0.2;
    c = pow(c, 2.2);
    float y = fract(texel.y) - 0.5;
    float lum = dot(c, float3(0.3, 0.59, 0.11));
    float w = mix(0.24, 0.40, lum);
    c *= exp(-(y * y) / (2.0 * w * w));
    int mx = int(in.pos.x) % 3;
    float3 m = float3(0.82);
    if (mx == 0) m.r = 1.12; else if (mx == 1) m.g = 1.12; else m.b = 1.12;
    c *= m;
    float2 v = cuv * (1.0 - cuv);
    c *= pow(clamp(v.x * v.y * 16.0, 0.0, 1.0), 0.18) * 1.45;
    // borda da tela arredondada
    float2 e = smoothstep(float2(0.0), float2(0.006), cuv) * smoothstep(float2(0.0), float2(0.006), 1.0 - cuv);
    c *= e.x * e.y;
    return float4(pow(clamp(c, 0.0, 1.0), 1.0 / 2.2), 1);
}
"""

private struct Uniforms { var texSize: SIMD2<Float>; var outSize: SIMD2<Float>; var mode: Int32 }

final class GameRenderer: NSObject, MTKViewDelegate {
    let device: MTLDevice
    private let queue: MTLCommandQueue
    private let pipeline: MTLRenderPipelineState
    private let linear: MTLSamplerState
    private var texture: MTLTexture?
    private var lastSeq: UInt64 = .max

    init?(view: MTKView) {
        guard let dev = MTLCreateSystemDefaultDevice(), let q = dev.makeCommandQueue() else { return nil }
        device = dev; queue = q
        do {
            let lib = try dev.makeLibrary(source: shaderSource, options: nil)
            let pd = MTLRenderPipelineDescriptor()
            pd.vertexFunction = lib.makeFunction(name: "vmain")
            pd.fragmentFunction = lib.makeFunction(name: "fmain")
            pd.colorAttachments[0].pixelFormat = .bgra8Unorm
            pipeline = try dev.makeRenderPipelineState(descriptor: pd)
        } catch { NSLog("shader: \(error)"); return nil }
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear
        sd.sAddressMode = .clampToEdge; sd.tAddressMode = .clampToEdge
        linear = dev.makeSamplerState(descriptor: sd)!
        super.init()
        view.device = dev
        view.colorPixelFormat = .bgra8Unorm
        view.clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
        view.preferredFramesPerSecond = 120
        view.delegate = self
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}

    func draw(in view: MTKView) {
        var gw = 256, gh = 240
        Emulator.shared.frame.read { ptr, w, h, seq in
            gw = w; gh = h
            if texture == nil || texture!.width != w || texture!.height != h {
                let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
                td.usage = .shaderRead
                texture = device.makeTexture(descriptor: td)
                lastSeq = .max
            }
            if seq != lastSeq {
                texture!.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: ptr, bytesPerRow: w * 4)
                lastSeq = seq
            }
        }
        guard let rp = view.currentRenderPassDescriptor, let drawable = view.currentDrawable,
              let cb = queue.makeCommandBuffer(), let enc = cb.makeRenderCommandEncoder(descriptor: rp), let tex = texture else { return }

        let s = Settings.shared
        let dw = Double(view.drawableSize.width), dh = Double(view.drawableSize.height)
        let par = s.tvAspect ? 8.0 / 7.0 : 1.0
        let dispW = Double(gw) * par
        var scale = min(dw / dispW, dh / Double(gh))
        if s.integerScale { scale = max(1, floor(scale)) }
        let vw = (dispW * scale).rounded(), vh = (Double(gh) * scale).rounded()
        enc.setViewport(MTLViewport(originX: ((dw - vw) / 2).rounded(), originY: ((dh - vh) / 2).rounded(),
                                    width: vw, height: vh, znear: 0, zfar: 1))
        var u = Uniforms(texSize: SIMD2(Float(gw), Float(gh)), outSize: SIMD2(Float(vw), Float(vh)), mode: Int32(s.filter.rawValue))
        enc.setRenderPipelineState(pipeline)
        enc.setFragmentTexture(tex, index: 0)
        enc.setFragmentSamplerState(linear, index: 0)
        enc.setFragmentBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 0)
        enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4)
        enc.endEncoding()
        cb.present(drawable)
        cb.commit()
    }
}

final class GameNSView: MTKView {
    override var acceptsFirstResponder: Bool { true }
    override func mouseDown(with event: NSEvent) {
        if event.clickCount == 2 { window?.toggleFullScreen(nil) }
    }
}

struct GameScreen: NSViewRepresentable {
    final class Coordinator { var renderer: GameRenderer? }
    func makeCoordinator() -> Coordinator { Coordinator() }
    func makeNSView(context: Context) -> GameNSView {
        let v = GameNSView(frame: .zero)
        context.coordinator.renderer = GameRenderer(view: v)
        return v
    }
    func updateNSView(_ nsView: GameNSView, context: Context) {}
}
