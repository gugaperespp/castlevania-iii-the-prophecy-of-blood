import SwiftUI
import AppKit
import GameController

// Menus do app pelo controle: direcional escolhe, um botão confirma e outro volta.
// Cada item se registra com .nav(...); a escolha anda pela posição dos itens na tela.

struct NavItem: Equatable {
    let id: String
    let layer: Int          // 0 menus, 1 painel, 2 pergunta: só a camada de cima recebe o controle
    let frame: CGRect
    let action: () -> Void
    let adjust: ((Int) -> Void)?
    static func == (a: NavItem, b: NavItem) -> Bool { a.id == b.id && a.layer == b.layer && a.frame == b.frame }
}

struct NavKey: PreferenceKey {
    static var defaultValue: [NavItem] = []
    static func reduce(value: inout [NavItem], nextValue: () -> [NavItem]) { value += nextValue() }
}

private struct NavLayerKey: EnvironmentKey { static let defaultValue = 0 }
extension EnvironmentValues { var navLayer: Int { get { self[NavLayerKey.self] } set { self[NavLayerKey.self] = newValue } } }

final class PadNav: ObservableObject {
    static let shared = PadNav()
    static let ok: UInt16 = 1 << 12, back: UInt16 = 1 << 13

    @Published private(set) var current: String?      // item marcado
    @Published private(set) var visible = false       // o controle foi o último usado (o mouse esconde a marca)
    var items: [NavItem] = [] { didSet { settle() } }

    private var remembered: [Int: String] = [:]
    private var armed = false
    private var prev: UInt16 = 0
    private var repeatAt = 0.0

    private init() {
        NSEvent.addLocalMonitorForEvents(matching: [.mouseMoved, .leftMouseDown]) { [weak self] e in
            if self?.visible == true { self?.visible = false }
            return e
        }
    }

    private var top: [NavItem] {
        let l = items.map(\.layer).max() ?? 0
        return items.filter { $0.layer == l }.sorted { ($0.frame.minY, $0.frame.minX) < ($1.frame.minY, $1.frame.minX) }
    }

    /// menu novo na tela: volta ao item em que estava, ou vai para o primeiro
    private func settle() {
        let t = top
        guard let first = t.first else { if current != nil { current = nil }; remembered = [:]; return }
        if let c = current, t.contains(where: { $0.id == c }) { return }
        if first.layer == 0 { remembered = remembered.filter { $0.key == 0 } }
        let want = remembered[first.layer].flatMap { r in t.first { $0.id == r } } ?? first
        select(want)
    }

    private func select(_ i: NavItem) { current = i.id; remembered[i.layer] = i.id }

    func reveal() { if !visible { visible = true } }
    /// menu aberto do zero: começa no primeiro item
    func forget() { remembered = [:]; current = nil }

    /// chamado a cada leitura do controle (thread principal); blocked = jogando ou app em segundo plano
    func tick(_ raw: UInt16, blocked: Bool, capturing: Bool) {
        defer { prev = raw }
        if blocked || capturing { armed = false; return }          // espera soltar o botão que abriu o menu
        if !armed { if raw == 0 { armed = true }; return }
        let new = raw & ~prev
        let dirs: [NesButton] = [.up, .down, .left, .right]
        let now = CACurrentMediaTime()
        if new & Self.back != 0 { AppState.shared.back(); return }
        if new & (Self.ok | 1 << NesButton.start.retroId) != 0 {
            guard let it = top.first(where: { $0.id == current }) else { return }
            reveal()
            armed = false
            DispatchQueue.main.async { it.action() }
            return
        }
        guard let d = dirs.first(where: { raw & (1 << $0.retroId) != 0 }) else { return }
        if new & (1 << d.retroId) != 0 { repeatAt = now + 0.38 }
        else if now >= repeatAt { repeatAt = now + 0.1 } else { return }
        if !visible { reveal(); return }                            // o primeiro toque só mostra onde está
        move(d)
    }

    private func move(_ d: NesButton) {
        let t = top
        guard let c = t.first(where: { $0.id == current }) else { settle(); return }
        if d == .left || d == .right {
            if let a = c.adjust { a(d == .right ? 1 : -1); return }
            let side = t.filter { $0.frame.maxY > c.frame.minY + 2 && $0.frame.minY < c.frame.maxY - 2
                && (d == .right ? $0.frame.minX >= c.frame.maxX - 2 : $0.frame.maxX <= c.frame.minX + 2) }
            if let n = side.min(by: { abs($0.frame.midX - c.frame.midX) < abs($1.frame.midX - c.frame.midX) }) { select(n) }
            return
        }
        let down = d == .down
        func gap(_ i: NavItem) -> CGFloat { down ? i.frame.minY - c.frame.maxY : c.frame.minY - i.frame.maxY }
        var pool = t.filter { gap($0) > -4 && $0.id != c.id }
        if pool.isEmpty {
            // nos menus, do último volta ao primeiro
            guard c.layer == 0, let end = down ? t.first : t.last else { return }
            select(end); return
        }
        let near = pool.map(gap).min()!
        pool = pool.filter { gap($0) < near + 12 }
        select(pool.min(by: { abs($0.frame.midX - c.frame.midX) < abs($1.frame.midX - c.frame.midX) })!)
    }
}

private struct NavModifier: ViewModifier {
    let id: String
    let ring: Bool
    let adjust: ((Int) -> Void)?
    let action: () -> Void
    @Environment(\.navLayer) var layer
    @ObservedObject var nav = PadNav.shared
    func body(content: Content) -> some View {
        content
            .background(GeometryReader { g in
                Color.clear.preference(key: NavKey.self, value: [NavItem(id: id, layer: layer, frame: g.frame(in: .global), action: action, adjust: adjust)])
            })
            .overlay {
                if ring && nav.visible && nav.current == id {
                    RoundedRectangle(cornerRadius: 9).strokeBorder(Look.ink, lineWidth: 2).padding(-4).allowsHitTesting(false)
                }
            }
    }
}

extension View {
    func nav(_ id: String, ring: Bool = true, adjust: ((Int) -> Void)? = nil, action: @escaping () -> Void) -> some View {
        modifier(NavModifier(id: id, ring: ring, adjust: adjust, action: action))
    }
}

/// roteiro de teste (desenvolvimento): PROPHECY_ROTEIRO="segundos:acao;..." e PROPHECY_SAIDA=pasta das capturas
enum NavTest {
    static var bits: UInt16 = 0
    private static var activity: Any?
    static let on = ProcessInfo.processInfo.environment["PROPHECY_ROTEIRO"] != nil
    static func start() {
        let env = ProcessInfo.processInfo.environment
        guard let script = env["PROPHECY_ROTEIRO"] else { return }
        var steps: [(Double, String)] = script.split(separator: ";").compactMap {
            let p = $0.split(separator: ":", maxSplits: 1).map(String.init)
            return p.count == 2 ? Double(p[0]).map { ($0, p[1]) } : nil
        }
        activity = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .latencyCritical], reason: "teste")
        let t0 = CACurrentMediaTime()
        let timer = Timer(timeInterval: 0.01, repeats: true) { _ in
            // uma ação por vez, para nenhum toque se juntar com o seguinte
            if let s = steps.first, CACurrentMediaTime() - t0 >= s.0 {
                steps.removeFirst()
                let p = ["", s.1]
                if p[1] == "esc" { AppState.shared.escape() }
                else if p[1] == "quit" { NSApp.terminate(nil) }
                else if p[1].hasPrefix("nav=") { bits = UInt16(p[1].dropFirst(4)) ?? 0 }
                else if p[1].hasPrefix("shot=") {
                    let s = AppState.shared
                    print(p[1], s.screen, "pausa", s.pauseMenu, "painel", s.panel.map { "\($0)" } ?? "-", "pergunta", s.confirmReset,
                          "item", PadNav.shared.current ?? "-", "marca", PadNav.shared.visible, "jogo", InputManager.shared.mask)
                    fflush(stdout)
                    if let v = NSApp.windows.first(where: { $0.isVisible })?.contentView, let r = v.bitmapImageRepForCachingDisplay(in: v.bounds) {
                        v.cacheDisplay(in: v.bounds, to: r)
                        try? r.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: (env["PROPHECY_SAIDA"] ?? ".") + "/" + p[1].dropFirst(5) + ".png"))
                    }
                }
            }
        }
        RunLoop.main.add(timer, forMode: .common)
    }
}
