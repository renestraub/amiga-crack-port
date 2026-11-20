// The game view: runs the Rust screen flow at 50 Hz (like the Amiga, PAL) on the display link, shows its picture
// letterboxed with sharp pixels, and passes touch (and a hardware keyboard, e.g. the Mac keyboard in the simulator)
// to it. Same job as rust/crack-app/src/main.rs on the desktop.
import CrackCore
import UIKit

final class GameView: UIView {
    private var flow: OpaquePointer?
    private let picture = CALayer()
    private var link: CADisplayLink?
    private var last: CFTimeInterval = 0
    private var behind: CFTimeInterval = 0 // time not yet stepped
    private var touch: UITouch? // the touch that drives the pointer (first finger only)

    private static let frameTime = 0.02 // 50 Hz

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .black
        isMultipleTouchEnabled = false
        picture.magnificationFilter = .nearest // sharp Amiga pixels
        picture.minificationFilter = .nearest
        layer.addSublayer(picture)
        let seed = UInt32(truncatingIfNeeded: UInt64(Date().timeIntervalSince1970 * 1000))
        let start = Self.startScreen()
        if let json = HallOfFame.load() {
            flow = json.withCString { crack_new(seed, start, $0) }
        } else {
            flow = crack_new(seed, start, nil)
        }
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    /// First screen: intro 1, or `--start intro2|menu|game|demo|hiscore` as launch argument (like the desktop app;
    /// `xcrun simctl launch <device> <bundle id> --start demo`, or the Xcode scheme's arguments).
    private static func startScreen() -> UInt32 {
        let args = ProcessInfo.processInfo.arguments
        guard let i = args.firstIndex(of: "--start"), i + 1 < args.count else { return UInt32(CRACK_START_INTRO1) }
        switch args[i + 1] {
        case "intro2": return UInt32(CRACK_START_INTRO2)
        case "menu": return UInt32(CRACK_START_MENU)
        case "game": return UInt32(CRACK_START_GAME)
        case "demo": return UInt32(CRACK_START_DEMO)
        case "hiscore": return UInt32(CRACK_START_HISCORE)
        default: return UInt32(CRACK_START_INTRO1)
        }
    }

    deinit {
        crack_free(flow)
    }

    // MARK: clock

    override func didMoveToWindow() {
        super.didMoveToWindow()
        link?.invalidate()
        link = nil
        guard window != nil else { return }
        let l = CADisplayLink(target: self, selector: #selector(tick(_:)))
        l.add(to: .main, forMode: .common)
        link = l
        last = 0
        becomeFirstResponder() // hardware keyboard
    }

    @objc private func tick(_ link: CADisplayLink) {
        let now = link.timestamp
        if last == 0 { last = now }
        behind += now - last
        last = now
        var n = 0
        while behind >= Self.frameTime && n < 5 {
            step()
            behind -= Self.frameTime
            n += 1
        }
        if behind > 0.1 { behind = 0 } // too far behind (app was in the background): skip
        if n > 0 { draw() }
    }

    private func step() {
        crack_step(flow)
        if let s = crack_take_saved(flow) {
            HallOfFame.save(String(cString: s))
            crack_string_free(s)
        }
    }

    // MARK: picture

    override func layoutSubviews() {
        super.layoutSubviews()
        crack_set_viewport(flow, Double(bounds.width), Double(bounds.height))
        draw()
    }

    private func draw() {
        let f = crack_frame(flow)
        guard let px = f.pixels, f.w > 0, f.h > 0 else { return }
        let (w, h) = (Int(f.w), Int(f.h))
        // 0x00RRGGBB words, read as little-endian xRGB
        let data = Data(bytes: px, count: w * h * 4) as CFData
        guard let provider = CGDataProvider(data: data),
              let image = CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                  bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
                                  provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
        else { return }
        let l = crack_layout(flow)
        CATransaction.begin()
        CATransaction.setDisableActions(true) // no implicit animations
        picture.contents = image
        // hires screens (xdiv 2) are w/2 lores pixels wide
        picture.frame = CGRect(x: l.x, y: l.y, width: Double(w / Int(max(f.xdiv, 1))) * l.scale, height: Double(h) * l.scale)
        CATransaction.commit()
    }

    // MARK: touch -> pointer + left button

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard touch == nil, let t = touches.first else { return }
        touch = t
        pointer(t)
        crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let t = touch, touches.contains(t) { pointer(t) }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let t = touch, touches.contains(t) else { return }
        pointer(t)
        crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        touch = nil
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        touchesEnded(touches, with: event)
    }

    private func pointer(_ t: UITouch) {
        let p = t.location(in: self)
        crack_pointer(flow, Double(p.x), Double(p.y))
    }

    // MARK: hardware keyboard

    override var canBecomeFirstResponder: Bool { true }

    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        if !keys(presses, down: true) { super.pressesBegan(presses, with: event) }
    }

    override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        if !keys(presses, down: false) { super.pressesEnded(presses, with: event) }
    }

    override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        if !keys(presses, down: false) { super.pressesCancelled(presses, with: event) }
    }

    private func keys(_ presses: Set<UIPress>, down: Bool) -> Bool {
        var used = false
        for p in presses {
            if let k = p.key, let code = Self.code(k) {
                crack_key(flow, code, down, false)
                used = true
            }
        }
        return used
    }

    /// UIKey -> crack.h key code (CRACK_KEY_* or the typed character).
    private static func code(_ k: UIKey) -> UInt32? {
        switch k.keyCode {
        case .keyboardEscape: return UInt32(CRACK_KEY_ESCAPE)
        case .keyboardReturnOrEnter, .keypadEnter: return UInt32(CRACK_KEY_ENTER)
        case .keyboardDeleteOrBackspace: return UInt32(CRACK_KEY_BACKSPACE)
        case .keyboardUpArrow: return UInt32(CRACK_KEY_UP)
        case .keyboardDownArrow: return UInt32(CRACK_KEY_DOWN)
        case .keyboardPageUp: return UInt32(CRACK_KEY_PAGE_UP)
        case .keyboardPageDown: return UInt32(CRACK_KEY_PAGE_DOWN)
        case .keyboardHome: return UInt32(CRACK_KEY_HOME)
        case .keyboardEnd: return UInt32(CRACK_KEY_END)
        case .keyboardSpacebar: return 0x20
        default:
            guard let c = k.characters.unicodeScalars.first, c.value >= 0x21 else { return nil }
            return c.value
        }
    }
}

/// The hall of fame list (JSON from the core), in the app's Application Support folder.
enum HallOfFame {
    private static var url: URL? {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?
            .appendingPathComponent("hiscore.json")
    }

    static func load() -> String? {
        guard let u = url else { return nil }
        return try? String(contentsOf: u, encoding: .utf8)
    }

    static func save(_ json: String) {
        guard let u = url else { return }
        do {
            try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true)
            try json.write(to: u, atomically: true, encoding: .utf8)
        } catch {
            print("hall of fame not saved: \(error)")
        }
    }
}
