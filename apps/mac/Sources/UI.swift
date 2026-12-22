import SwiftUI
import AppKit
import UniformTypeIdentifiers

// MARK: estilo

enum Look {
    static let accent = Color(red: 0.80, green: 0.09, blue: 0.16)
    static let accentSoft = Color(red: 1.0, green: 0.45, blue: 0.47)
    static let ink = Color(red: 0.93, green: 0.90, blue: 0.86)
    static let card = Color(red: 0.035, green: 0.03, blue: 0.045).opacity(0.95)
    static func display(_ size: CGFloat) -> Font { .custom("BodoniSvtyTwoSCITCTT-Book", size: size) }
    static func image(_ name: String) -> NSImage? {
        Bundle.main.url(forResource: name, withExtension: "png").flatMap { NSImage(contentsOf: $0) }
    }
}

// MARK: estado

enum Screen { case setup, home, game }
enum Panel { case controls, video }

final class AppState: ObservableObject {
    static let shared = AppState()
    @Published var screen: Screen = .setup { didSet { sync() } }
    @Published var panel: Panel? { didSet { sync(); showMark() } }
    @Published var pauseMenu = false { didSet { if pauseMenu { PadNav.shared.forget() }; sync(); showMark() } }
    @Published var started = false
    @Published var isFullScreen = false
    @Published var fatal: String?
    @Published var confirmReset = false { didSet { sync(); showMark() } }
    @Published var showHint = false
    @Published var setupError: String?
    private var active = true

    init() {
        screen = Rom.ensureReady() ? .home : .setup
        let nc = NotificationCenter.default
        nc.addObserver(forName: NSApplication.didBecomeActiveNotification, object: nil, queue: .main) { [weak self] _ in self?.active = true; self?.sync() }
        nc.addObserver(forName: NSApplication.didResignActiveNotification, object: nil, queue: .main) { [weak self] _ in self?.active = false; self?.sync() }
        nc.addObserver(forName: NSWindow.didEnterFullScreenNotification, object: nil, queue: .main) { [weak self] _ in self?.isFullScreen = true }
        nc.addObserver(forName: NSWindow.didExitFullScreenNotification, object: nil, queue: .main) { [weak self] _ in self?.isFullScreen = false }
        InputManager.shared.onEscape = { [weak self] in self?.escape() ?? false }
        if screen == .home { MenuMusic.shared.ensureRecorded() }
        DispatchQueue.main.async { self.sync() }
    }

    var playing: Bool { screen == .game && !pauseMenu && panel == nil && !confirmReset && (active || NavTest.on) }

    /// com controle ligado, todo menu já abre com um item marcado
    private func showMark() {
        if !playing && (InputManager.shared.controllerName != nil || NavTest.on) { PadNav.shared.reveal() }
    }

    private func sync() {
        let p = playing
        if screen == .game { MenuMusic.shared.stop() } else if active { MenuMusic.shared.play(volume: Settings.shared.volume) } else { MenuMusic.shared.pause() }
        Emulator.shared.paused = !p
        if InputManager.shared.gameActive != p {
            InputManager.shared.gameActive = p
            InputManager.shared.releaseAll()
        }
        if p { NSCursor.setHiddenUntilMouseMoves(true) }
    }

    func play() {
        if !Emulator.shared.loaded {
            do { try Emulator.shared.start(rom: Rom.gameURL, saveFile: Rom.saveURL, dataDir: Rom.dataDir) }
            catch { fatal = error.localizedDescription; return }
            started = true
            showHint = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 4.5) { self.showHint = false }
        }
        pauseMenu = false
        panel = nil
        screen = .game
    }

    @discardableResult
    func escape() -> Bool {
        if confirmReset { confirmReset = false; return true }
        if panel != nil { panel = nil; return true }
        if screen == .game { pauseMenu.toggle(); return true }
        return false
    }

    /// "voltar" do controle
    func back() {
        if fatal != nil { fatal = nil }
        else if screen == .setup { if Rom.ensureReady() { setupError = nil; screen = .home } }
        else if !playing { escape() }
    }

    func toHome() { pauseMenu = false; panel = nil; screen = .home }
    func reset() { Emulator.shared.reset(); play() }
    func toggleFullScreen() { NSApp.keyWindow?.toggleFullScreen(nil) }
}

// MARK: app

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
    func applicationWillTerminate(_ notification: Notification) { Emulator.shared.shutdown() }
    // ROM arrastada para o ícone do app ou aberta com "Abrir com"
    func application(_ application: NSApplication, open urls: [URL]) {
        guard let url = urls.first else { return }
        let st = AppState.shared
        guard !st.started else { return }
        do {
            try Rom.install(from: url)
            st.setupError = nil
            st.screen = .home
        } catch {
            st.setupError = error.localizedDescription
            st.screen = .setup
        }
    }
    func applicationDidFinishLaunching(_ notification: Notification) {
        _ = InputManager.shared
        NSApp.windows.forEach { $0.backgroundColor = .black; $0.isMovableByWindowBackground = false; $0.acceptsMouseMovedEvents = true }
        NavTest.start()
    }
}

@main
struct ProphecyApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) var delegate
    @StateObject private var state = AppState.shared
    @StateObject private var input = InputManager.shared
    @StateObject private var settings = Settings.shared

    init() { _ = Recorder.runIfRequested() }   // modo gravador: roda e sai antes de abrir janela

    var body: some Scene {
        Window("Castlevania III - The Prophecy of Blood", id: "main") {
            RootView()
                .environmentObject(state)
                .environmentObject(input)
                .environmentObject(settings)
                .frame(minWidth: 780, minHeight: 640)
                .preferredColorScheme(.dark)
        }
        .windowStyle(.hiddenTitleBar)
        .defaultSize(width: 980, height: 800)
        .commands {
            CommandGroup(replacing: .newItem) {}
            CommandMenu(L("Jogo", "Game")) {
                Button(L("Menu", "Menu")) { state.escape() }.disabled(state.screen != .game)
                Button(L("Reiniciar o jogo", "Reset game")) { state.confirmReset = true }
                    .keyboardShortcut("r").disabled(!state.started)
                Divider()
                Button(L("Controles…", "Controls…")) { state.panel = .controls }.keyboardShortcut(",")
                Button(L("Vídeo e som…", "Video and sound…")) { state.panel = .video }
            }
        }
    }
}

// MARK: telas

struct RootView: View {
    @EnvironmentObject var state: AppState

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            switch state.screen {
            case .setup: Backdrop { SetupView() }
            case .home: Backdrop { HomeView() }
            case .game: GameView()
            }
            if let p = state.panel {
                Color.black.opacity(state.screen == .game ? 0.25 : 0.55).ignoresSafeArea()
                    .onTapGesture { state.panel = nil }
                Group {
                    switch p {
                    case .controls: ControlsPanel()
                    case .video: VideoPanel()
                    }
                }
                .transition(.identity)
                .environment(\.navLayer, 1)
            }
            if state.confirmReset {
                Dialog(title: L("Reiniciar o jogo?", "Reset the game?"),
                       text: L("O que não foi salvo dentro do jogo se perde. Os slots salvos ficam.",
                               "Anything not saved in the game is lost. Saved slots are kept."),
                       ok: L("Reiniciar", "Reset"), cancel: L("Cancelar", "Cancel"),
                       onOk: { state.confirmReset = false; state.reset() }, onCancel: { state.confirmReset = false })
            } else if let f = state.fatal {
                Dialog(title: L("Não deu para abrir o jogo", "Couldn't start the game"), text: f,
                       ok: "OK", cancel: nil, onOk: { state.fatal = nil }, onCancel: {})
            }
        }
        .onPreferenceChange(NavKey.self) { PadNav.shared.items = $0 }
    }
}

/// pergunta no estilo do app (o alerta do sistema não aceita o controle)
struct Dialog: View {
    let title: String, text: String, ok: String
    let cancel: String?
    let onOk: () -> Void, onCancel: () -> Void
    var body: some View {
        ZStack {
            Color.black.opacity(0.55).ignoresSafeArea().contentShape(Rectangle()).onTapGesture(perform: onCancel)
            VStack(alignment: .leading, spacing: 16) {
                Text(title).font(Look.display(24)).foregroundColor(Look.ink)
                Text(text).font(.system(size: 13)).foregroundColor(.white.opacity(0.75)).fixedSize(horizontal: false, vertical: true)
                HStack(spacing: 14) {
                    if let cancel {
                        Button(cancel, action: onCancel).buttonStyle(.bordered).nav("dlg.cancel", action: onCancel)
                    }
                    Button(ok, action: onOk).buttonStyle(.borderedProminent).tint(Look.accent).nav("dlg.ok", action: onOk)
                }
                .controlSize(.large)
            }
            .padding(26)
            .frame(width: 440, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 14).fill(Look.card).shadow(color: .black.opacity(0.6), radius: 30))
        }
        .environment(\.navLayer, 2)
    }
}

struct Backdrop<Content: View>: View {
    @ViewBuilder var content: Content
    var body: some View {
        ZStack {
            GeometryReader { g in
                if let img = Look.image("fundo") {
                    Image(nsImage: img).interpolation(.none).resizable().aspectRatio(contentMode: .fill)
                        .frame(width: g.size.width, height: g.size.height).clipped()
                }
            }
            .ignoresSafeArea()
            LinearGradient(colors: [.black.opacity(0.15), .black.opacity(0.55), .black.opacity(0.92)],
                           startPoint: .top, endPoint: .bottom).ignoresSafeArea()
            content
        }
    }
}

struct Logo: View {
    var width: CGFloat = 470
    var body: some View {
        if let img = Look.image("logo") {
            Image(nsImage: img).interpolation(.none).resizable().scaledToFit()
                .frame(maxWidth: width)
                .shadow(color: .black.opacity(0.9), radius: 10)
        }
    }
}

struct MenuItem: View {
    let id: String
    let title: String
    var action: () -> Void
    @State private var over = false
    @ObservedObject private var nav = PadNav.shared
    private var hover: Bool { nav.visible ? nav.current == id : over }
    var body: some View {
        Button(action: action) {
            HStack(spacing: 14) {
                Text("✚").font(.system(size: 15, weight: .bold)).foregroundColor(Look.accent).opacity(hover ? 1 : 0)
                Text(title).font(Look.display(30)).tracking(2)
                    .foregroundColor(hover ? Look.accentSoft : Look.ink)
                Text("✚").font(.system(size: 15, weight: .bold)).foregroundColor(.clear)
            }
            .padding(.vertical, 3)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .onHover { over = $0 }
        .nav(id, ring: false, action: action)
    }
}

// MARK: ROM

struct SetupView: View {
    @EnvironmentObject var state: AppState
    @State private var targeted = false
    @State private var ok = false

    var body: some View {
        VStack(spacing: 26) {
            Logo(width: 420)
            VStack(alignment: .leading, spacing: 16) {
                Text(L("Para começar, escolha a sua ROM", "To begin, choose your ROM"))
                    .font(Look.display(28)).foregroundColor(Look.ink)
                Text(L("Este app não traz o jogo da Konami. Ele transforma a sua cópia do Castlevania III em The Prophecy of Blood. Você só faz isso uma vez.",
                       "This app doesn't include Konami's game. It turns your copy of Castlevania III into The Prophecy of Blood. You only do this once."))
                    .font(.system(size: 13)).foregroundColor(.white.opacity(0.75)).fixedSize(horizontal: false, vertical: true)

                VStack(alignment: .leading, spacing: 8) {
                    Text(L("ROM NECESSÁRIA", "REQUIRED ROM")).font(.system(size: 10, weight: .semibold)).tracking(1.5).foregroundColor(Look.accentSoft)
                    HStack {
                        Text(Rom.expectedName + ".nes").font(.system(size: 14, weight: .medium, design: .monospaced)).textSelection(.enabled)
                        Spacer()
                        Button {
                            NSPasteboard.general.clearContents()
                            NSPasteboard.general.setString(Rom.expectedName, forType: .string)
                        } label: { Image(systemName: "doc.on.doc") }
                        .buttonStyle(.borderless).help(L("Copiar o nome", "Copy the name"))
                    }
                    Text("CRC32  \(Rom.expectedCRCText)").font(.system(size: 12, design: .monospaced)).foregroundColor(.white.opacity(0.6)).textSelection(.enabled)
                }
                .padding(14)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color.white.opacity(0.06)))

                dropZone

                Text(L("Aceita .nes com ou sem cabeçalho, ou .zip. Também dá para arrastar a ROM até o ícone do app. A ROM fica só neste Mac.",
                       "Accepts .nes with or without header, or .zip. You can also drop the ROM on the app icon. The ROM stays on this Mac."))
                    .font(.system(size: 11)).foregroundColor(.white.opacity(0.5))
                if let error = state.setupError {
                    Label(error, systemImage: "exclamationmark.triangle.fill")
                        .font(.system(size: 12)).foregroundColor(Look.accentSoft).fixedSize(horizontal: false, vertical: true)
                }
            }
            .padding(28)
            .frame(width: 560)
            .background(RoundedRectangle(cornerRadius: 14).fill(Look.card))
        }
        .padding(30)
    }

    var dropZone: some View {
        VStack(spacing: 10) {
            Image(systemName: ok ? "checkmark.circle.fill" : "arrow.down.doc")
                .font(.system(size: 30)).foregroundColor(ok ? .green : (targeted ? Look.accentSoft : .white.opacity(0.7)))
            Text(ok ? L("ROM conferida!", "ROM verified!") : L("Arraste a ROM para cá", "Drop the ROM here"))
                .font(.system(size: 14, weight: .medium))
            Button(L("Escolher arquivo…", "Choose file…")) { choose() }
                .buttonStyle(.borderedProminent).tint(Look.accent).controlSize(.large)
                .nav("setup.choose") { choose() }
        }
        .frame(maxWidth: .infinity)
        .padding(.vertical, 22)
        .background(
            RoundedRectangle(cornerRadius: 10)
                .strokeBorder(style: StrokeStyle(lineWidth: 1.5, dash: [6, 5]))
                .foregroundColor(targeted ? Look.accentSoft : .white.opacity(0.25))
                .background(RoundedRectangle(cornerRadius: 10).fill(targeted ? Look.accent.opacity(0.12) : .clear))
        )
        .onDrop(of: [.fileURL], isTargeted: $targeted) { providers in
            guard let p = providers.first else { return false }
            _ = p.loadObject(ofClass: URL.self) { url, _ in
                if let url { DispatchQueue.main.async { load(url) } }
            }
            return true
        }
    }

    func choose() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [UTType(filenameExtension: "nes") ?? .data, .zip]
        panel.allowsOtherFileTypes = true
        panel.message = L("Escolha a ROM \(Rom.expectedName)", "Choose the ROM \(Rom.expectedName)")
        if panel.runModal() == .OK, let url = panel.url { load(url) }
    }

    func load(_ url: URL) {
        do {
            try Rom.install(from: url)
            state.setupError = nil; ok = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.9) { state.screen = .home }
        } catch {
            ok = false
            state.setupError = error.localizedDescription
        }
    }
}

// MARK: menu inicial

struct HomeView: View {
    @EnvironmentObject var state: AppState
    var body: some View {
        VStack(spacing: 0) {
            Spacer(minLength: 30)
            Logo()
            Spacer(minLength: 30)
            VStack(spacing: 4) {
                MenuItem(id: "home.play", title: state.started ? L("Continuar", "Continue") : L("Jogar", "Play")) { state.play() }
                if state.started { MenuItem(id: "home.reset", title: L("Reiniciar", "Reset")) { state.confirmReset = true } }
                MenuItem(id: "home.controls", title: L("Controles", "Controls")) { state.panel = .controls }
                MenuItem(id: "home.video", title: L("Vídeo e som", "Video and sound")) { state.panel = .video }
                MenuItem(id: "home.quit", title: L("Sair", "Quit")) { NSApp.terminate(nil) }
            }
            Spacer(minLength: 30)
            HStack(spacing: 14) {
                Label(L("ROM conferida", "ROM verified"), systemImage: "checkmark.seal.fill").foregroundColor(.white.opacity(0.5))
                if !state.started {
                    Button(L("Trocar ROM", "Change ROM")) { state.screen = .setup }.buttonStyle(.link)
                        .nav("home.rom") { state.screen = .setup }
                }
                Spacer()
                Text(L("Return joga · ⌘, controles", "Return plays · ⌘, controls")).foregroundColor(.white.opacity(0.4))
            }
            .font(.system(size: 11))
            .padding(.horizontal, 24).padding(.bottom, 16)
        }
        .background(Button("") { if state.panel == nil && !state.confirmReset { state.play() } }.keyboardShortcut(.defaultAction).opacity(0))
    }
}

// MARK: jogo

struct GameView: View {
    @EnvironmentObject var state: AppState
    @EnvironmentObject var input: InputManager
    var body: some View {
        ZStack {
            GameScreen().ignoresSafeArea()
            if state.pauseMenu && state.panel == nil {
                Color.black.opacity(0.82).ignoresSafeArea()
                VStack(spacing: 4) {
                    Text(L("PAUSA", "PAUSED")).font(Look.display(20)).tracking(6).foregroundColor(Look.accentSoft).padding(.bottom, 14)
                    MenuItem(id: "pause.continue", title: L("Continuar", "Continue")) { state.pauseMenu = false }
                    MenuItem(id: "pause.controls", title: L("Controles", "Controls")) { state.panel = .controls }
                    MenuItem(id: "pause.video", title: L("Vídeo e som", "Video and sound")) { state.panel = .video }
                    MenuItem(id: "pause.full", title: state.isFullScreen ? L("Sair da tela cheia", "Exit full screen") : L("Tela cheia", "Full screen")) { state.toggleFullScreen() }
                    MenuItem(id: "pause.reset", title: L("Reiniciar", "Reset")) { state.confirmReset = true }
                    MenuItem(id: "pause.home", title: L("Menu inicial", "Main menu")) { state.toHome() }
                    Text(L("Esc volta ao jogo · o save do jogo é gravado sozinho", "Esc returns to the game · in-game saves are stored automatically"))
                        .font(.system(size: 11)).foregroundColor(.white.opacity(0.45)).padding(.top, 18)
                    if input.controllerName != nil {
                        Text(L("Controle: direcional escolhe · \(input.navOkName) confirma · \(input.navBackName) volta",
                               "Controller: D-pad chooses · \(input.navOkName) confirms · \(input.navBackName) goes back"))
                            .font(.system(size: 11)).foregroundColor(.white.opacity(0.45)).padding(.top, 4)
                    }
                }
            }
            if state.showHint && !state.pauseMenu {
                VStack {
                    Spacer()
                    Text(L("Esc abre o menu  ·  duplo clique: tela cheia", "Esc opens the menu  ·  double-click: full screen"))
                        .font(.system(size: 12, weight: .medium))
                        .padding(.horizontal, 14).padding(.vertical, 8)
                        .background(Capsule().fill(.black.opacity(0.75)))
                        .padding(.bottom, 22)
                }
                .allowsHitTesting(false)
            }
        }
    }
}

// MARK: painéis

struct PanelCard<Content: View>: View {
    let title: String
    var width: CGFloat = 640
    @ViewBuilder var content: Content
    @EnvironmentObject var state: AppState
    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack {
                Text(title).font(Look.display(30)).foregroundColor(Look.ink)
                Spacer()
                Button(L("Pronto", "Done")) { state.panel = nil }
                    .keyboardShortcut(.cancelAction)
                    .buttonStyle(.borderedProminent).tint(Look.accent)
                    .nav("panel.done") { state.panel = nil }
            }
            content
        }
        .padding(28)
        .frame(width: width)
        .background(RoundedRectangle(cornerRadius: 14).fill(Look.card).shadow(color: .black.opacity(0.6), radius: 30))
    }
}

struct BindCell: View {
    var id = ""
    let text: String
    let waiting: Bool
    var enabled = true
    let action: () -> Void
    @State private var hover = false
    var body: some View {
        Button(action: action) {
            Text(waiting ? L("aperte…", "press…") : text)
                .font(.system(size: 13, weight: .medium, design: waiting ? .default : .rounded))
                .foregroundColor(waiting ? .white : (enabled ? Look.ink : .white.opacity(0.4)))
                .lineLimit(1)
                .frame(maxWidth: .infinity, minHeight: 30)
                .background(
                    RoundedRectangle(cornerRadius: 6)
                        .fill(waiting ? Look.accent : Color.white.opacity(hover && enabled ? 0.13 : 0.07))
                )
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
        .onHover { hover = $0 }
        .modifier(OptionalNav(id: enabled ? id : "", action: action))
    }
}

private struct OptionalNav: ViewModifier {
    let id: String
    let action: () -> Void
    func body(content: Content) -> some View { if id.isEmpty { content } else { content.nav(id, action: action) } }
}

struct ControlsPanel: View {
    @EnvironmentObject var input: InputManager

    var body: some View {
        PanelCard(title: L("Controles", "Controls")) {
            HStack(spacing: 8) {
                Image(systemName: "gamecontroller.fill").foregroundColor(input.controllerName == nil ? .white.opacity(0.4) : .green)
                Text(input.controllerName.map { L("\($0) conectado", "\($0) connected") }
                     ?? L("Nenhum controle conectado. Ligue um por Bluetooth ou cabo, ou jogue no teclado.",
                          "No controller connected. Pair one by Bluetooth or cable, or play on the keyboard."))
                    .font(.system(size: 12)).foregroundColor(.white.opacity(0.75))
            }
            if input.showsHID {
                Text(L("Controle genérico: cada modelo numera os botões de um jeito. Se algum estiver trocado, clique no campo e aperte o botão que você quer.",
                       "Generic controller: every model numbers its buttons differently. If one is wrong, click the field and press the button you want."))
                    .font(.system(size: 11)).foregroundColor(.white.opacity(0.5)).fixedSize(horizontal: false, vertical: true)
            }

            Grid(alignment: .leading, horizontalSpacing: 14, verticalSpacing: 7) {
                GridRow {
                    Text(L("BOTÃO DO NES", "NES BUTTON"))
                    Text(L("TECLADO", "KEYBOARD"))
                    Text(L("CONTROLE", "CONTROLLER"))
                }
                .font(.system(size: 10, weight: .semibold)).tracking(1.2).foregroundColor(Look.accentSoft)
                ForEach(NesButton.allCases) { b in
                    GridRow {
                        VStack(alignment: .leading, spacing: 1) {
                            Text(b.label).font(.system(size: 14, weight: .semibold)).foregroundColor(Look.ink)
                            if !b.hint.isEmpty { Text(b.hint).font(.system(size: 11)).foregroundColor(.white.opacity(0.5)) }
                        }
                        .frame(width: 170, alignment: .leading)
                        BindCell(id: "key." + b.rawValue, text: input.keyNames[b] ?? "—",
                                 waiting: input.capturing?.button == b && input.capturing?.pad == false) {
                            input.beginCapture(b, pad: false)
                        }
                        if b.isDirection {
                            BindCell(text: L("D-pad / analógico", "D-pad / stick"), waiting: false, enabled: false) {}
                        } else {
                            BindCell(id: "pad." + b.rawValue, text: input.padLabel(b),
                                     waiting: input.capturing?.button == b && input.capturing?.pad == true) {
                                input.beginCapture(b, pad: true)
                            }
                        }
                    }
                }
            }

            HStack {
                Text(input.capturing == nil
                     ? L("Escolha um campo e aperte a tecla ou o botão novo. Esc cancela.", "Choose a field, then press the new key or button. Esc cancels.")
                     : (input.capturing!.pad ? L("Aperte um botão no controle… (Esc cancela)", "Press a controller button… (Esc cancels)")
                                             : L("Aperte uma tecla… (Esc cancela)", "Press a key… (Esc cancels)")))
                    .font(.system(size: 11)).foregroundColor(input.capturing == nil ? .white.opacity(0.5) : Look.accentSoft)
                Spacer()
                Button(L("Restaurar padrão", "Restore defaults")) { input.restoreDefaults() }.buttonStyle(.bordered)
                    .nav("controls.defaults") { input.restoreDefaults() }
            }
        }
        .onDisappear { input.cancelCapture() }
    }
}

struct VideoPanel: View {
    @EnvironmentObject var settings: Settings
    @EnvironmentObject var state: AppState

    var body: some View {
        PanelCard(title: L("Vídeo e som", "Video and sound")) {
            Text(L("FILTRO", "FILTER")).font(.system(size: 10, weight: .semibold)).tracking(1.2).foregroundColor(Look.accentSoft)
            LazyVGrid(columns: [GridItem(.flexible(), spacing: 10), GridItem(.flexible(), spacing: 10)], spacing: 10) {
                ForEach(VideoFilter.allCases) { f in
                    let on = settings.filter == f
                    Button { settings.filter = f } label: {
                        HStack(alignment: .top, spacing: 10) {
                            Image(systemName: on ? "largecircle.fill.circle" : "circle")
                                .foregroundColor(on ? Look.accentSoft : .white.opacity(0.4))
                            VStack(alignment: .leading, spacing: 3) {
                                Text(f.title).font(.system(size: 14, weight: .semibold)).foregroundColor(Look.ink)
                                Text(f.detail).font(.system(size: 11)).foregroundColor(.white.opacity(0.55))
                                    .fixedSize(horizontal: false, vertical: true)
                            }
                            Spacer(minLength: 0)
                        }
                        .padding(12)
                        .frame(maxWidth: .infinity, minHeight: 64, alignment: .topLeading)
                        .background(RoundedRectangle(cornerRadius: 8).fill(on ? Look.accent.opacity(0.22) : Color.white.opacity(0.06)))
                        .overlay(RoundedRectangle(cornerRadius: 8).strokeBorder(on ? Look.accent : .clear, lineWidth: 1.5))
                        .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .nav("filter.\(f.id)") { settings.filter = f }
                }
            }
            if state.screen != .game {
                Text(L("Dica: abra este painel com Esc durante o jogo para ver o filtro na hora.",
                       "Tip: open this panel with Esc while playing to see the filter live."))
                    .font(.system(size: 11)).foregroundColor(.white.opacity(0.45))
            }

            Text(L("IMAGEM", "PICTURE")).font(.system(size: 10, weight: .semibold)).tracking(1.2).foregroundColor(Look.accentSoft).padding(.top, 4)
            VStack(alignment: .leading, spacing: 10) {
                SettingRow(title: L("Proporção da TV (8:7)", "TV aspect ratio (8:7)"),
                           detail: L("Como no aparelho original. Desligado, os pixels ficam quadrados.", "As on the real console. Off gives square pixels."),
                           isOn: $settings.tvAspect)
                SettingRow(title: L("Escala inteira", "Integer scaling"),
                           detail: L("Todos os pixels do mesmo tamanho, com bordas pretas em volta.", "Every pixel the same size, with black borders."),
                           isOn: $settings.integerScale)
                SettingRow(title: L("Tela cheia", "Full screen"),
                           detail: L("Também com ⌃⌘F ou duplo clique na imagem do jogo.", "Also ⌃⌘F or double-click the game picture."),
                           isOn: Binding(get: { state.isFullScreen }, set: { _ in state.toggleFullScreen() }))
            }

            Text(L("SOM", "SOUND")).font(.system(size: 10, weight: .semibold)).tracking(1.2).foregroundColor(Look.accentSoft).padding(.top, 4)
            HStack(spacing: 10) {
                Image(systemName: "speaker.fill").foregroundColor(.white.opacity(0.5))
                Slider(value: $settings.volume, in: 0 ... 1).tint(Look.accent)
                    .nav("volume", adjust: { settings.volume = min(1, max(0, ((settings.volume * 20).rounded() + Double($0)) / 20)) }) {}
                Image(systemName: "speaker.wave.3.fill").foregroundColor(.white.opacity(0.5))
                Text("\(Int(settings.volume * 100))%").font(.system(size: 12, design: .monospaced)).frame(width: 40, alignment: .trailing)
            }
        }
    }
}

struct SettingRow: View {
    let title: String
    let detail: String
    @Binding var isOn: Bool
    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 1) {
                Text(title).font(.system(size: 13))
                Text(detail).font(.system(size: 11)).foregroundColor(.white.opacity(0.5))
            }
            Spacer()
            Toggle("", isOn: $isOn).labelsHidden().toggleStyle(.switch).tint(Look.accent)
                .nav("set." + title) { isOn.toggle() }
        }
    }
}
