// The game view: runs the C core's screen flow at 50 Hz (like the Amiga, PAL) on the display link, shows its picture
// letterboxed with sharp pixels, and passes touch (and a hardware keyboard, e.g. the Mac keyboard in the simulator)
// to it; plays the sound (GameAudio) and shows on-screen Esc and pause buttons where they apply. Same job as
// port/desktop/main.c on the desktop.
import CrackCore
import UIKit

final class GameView: UIView {
    private var flow: OpaquePointer?
    private let picture = CALayer()
    private let pad = CAShapeLayer() // faint frame: where to move the thumb in the game (drawn here, not by the core)
    private var link: CADisplayLink?
    private var last: CFTimeInterval = 0
    private var behind: CFTimeInterval = 0 // time not yet stepped
    private var touch: UITouch? // the touch that drives the pointer (first finger only)
    private var audio: GameAudio?
    private let escButton = GameView.overlayButton("xmark", label: "End") // Esc: end the game, close the hall of fame
    private let pauseButton = GameView.overlayButton("pause.fill", label: "Pause") // Space in the game

    private let nameField = NameField() // hidden: brings up the soft keyboard for the hall of fame name entry
    private var nameEntry = false // the hall of fame shown now is a new-high-score name entry
    private var pauseShowsPlay = false
    private var picker: StagePicker?
    private let coconutPad = CoconutPad() // buttons of the coconut game
    private var resignObserver: NSObjectProtocol?

    private static let frameTime = 0.02 // 50 Hz

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .black
        isMultipleTouchEnabled = false
        picture.magnificationFilter = .nearest // sharp Amiga pixels
        picture.minificationFilter = .nearest
        layer.addSublayer(picture)
        pad.isHidden = true
        layer.addSublayer(pad)
        stylePad(strong: true, animated: false)
        let seed = UInt32(truncatingIfNeeded: UInt64(Date().timeIntervalSince1970 * 1000))
        let start = Self.startScreen()
        if let json = HallOfFame.load() {
            flow = json.withCString { crack_new(seed, start, $0) }
        } else {
            flow = crack_new(seed, start, nil)
        }
        audio = GameAudio(flow: flow)
        escButton.addAction(UIAction { [weak self] _ in self?.tapKey(UInt32(CRACK_KEY_ESCAPE)) }, for: .touchUpInside)
        pauseButton.addAction(UIAction { [weak self] _ in self?.togglePause() }, for: .touchUpInside)
        coconutPad.isHidden = true
        coconutPad.onDirection = { [weak self] d in
            guard let self else { return }
            crack_key(self.flow, UInt32(CRACK_KEY_LEFT), d < 0, false)
            crack_key(self.flow, UInt32(CRACK_KEY_RIGHT), d > 0, false)
        }
        coconutPad.onJump = { [weak self] in // a click: the core keeps it for one frame; ends a pause instead
            guard let self else { return }
            crack_button(self.flow, UInt32(CRACK_BUTTON_LEFT), true)
            crack_button(self.flow, UInt32(CRACK_BUTTON_LEFT), false)
        }
        addSubview(coconutPad) // below the Esc / pause buttons
        addSubview(escButton)
        addSubview(pauseButton)
        nameField.frame = CGRect(x: -100, y: -100, width: 1, height: 1) // off screen, but not hidden (it must be able to focus)
        nameField.onText = { [weak self] code in
            self?.tapKey(code)
            if code == UInt32(CRACK_KEY_ENTER) { self?.endNameEntry() } // Enter ends the name (and the keyboard)
        }
        addSubview(nameField)
        // pause the game when the app stops being active (app switcher, call, control centre, lock)
        resignObserver = NotificationCenter.default.addObserver(forName: UIApplication.willResignActiveNotification, object: nil,
                                                               queue: .main) { [weak self] _ in self?.pauseGame() }
        updateButtons()
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    /// First screen: intro 1, or `--start intro2|menu|game|demo|hiscore|coconut` as launch argument (like the desktop app;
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
        case "coconut": return UInt32(CRACK_START_COCONUT)
        default: return UInt32(CRACK_START_INTRO1)
        }
    }

    deinit {
        if let o = resignObserver { NotificationCenter.default.removeObserver(o) }
        audio = nil // stops the audio output before the flow (and its mixer) goes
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
        if n > 0 {
            // the page that adds the coconut game's bonus is on the game screen but has no play field: centred, no pad
            var screen = inGame ? crack_screen(flow) : nil
            if screen == UInt32(CRACK_SCREEN_GAME) && !crack_play_field(flow) { screen = nil }
            if screen != gameLayout { // entering / leaving the game or the coconut game: other picture position
                gameLayout = screen
                coconutPad.reset()
                coconutPad.isHidden = screen != UInt32(CRACK_SCREEN_COCONUT)
                padSteps = 0
                setNeedsLayout()
                layoutIfNeeded()
            }
            draw()
            updateButtons()
            updatePad(steps: n)
        }
    }

    private func step() {
        if fling != 0 {
            if crack_screen(flow) == UInt32(CRACK_SCREEN_HISCORE) && abs(fling) > Self.flingMin {
                crack_drag(flow, Double(fling) * Self.frameTime)
                fling *= Self.flingFriction
            } else {
                fling = 0
            }
        }
        crack_step(flow)
        if let s = crack_take_saved(flow) {
            HallOfFame.save(String(cString: s))
            crack_string_free(s)
        }
    }

    // MARK: picture

    override func layoutSubviews() {
        super.layoutSubviews()
        layoutArea()
        crack_set_viewport(flow, Double(area.width), Double(area.height))
        layoutButtons()
        draw()
    }

    override func safeAreaInsetsDidChange() {
        super.safeAreaInsetsDidChange()
        setNeedsLayout()
    }

    // In the game on a phone the picture moves to the left and the score panel + the black margin right of it become
    // the touch pad. The pad ends well above the bottom edge: a touch that STARTS near that edge can switch apps (home
    // gesture), so touches starting below the pad are ignored, which teaches the thumb to stay higher. Other screens,
    // and displays without a free margin (iPad), show the picture centred and have no pad.
    private var gameLayout: UInt32? // the game screen that is laid out (CRACK_SCREEN_GAME / _COCONUT)
    private var area = CGRect.zero // the part of the view that the core's viewport covers
    private var padRect: CGRect? // nil = no pad
    private static let padBottom: CGFloat = 60 // points kept free at the bottom edge
    private static let padMargin: CGFloat = 80 // a pad needs this much free width right of the picture
    private static let panelX: CGFloat = 220 // score panel: left edge in the 320 pixel wide picture

    private func layoutArea() {
        area = bounds
        padRect = nil
        let inset = window?.safeAreaInsets ?? safeAreaInsets
        let w = bounds.height * 320 / 200
        if gameLayout == UInt32(CRACK_SCREEN_GAME) && UIDevice.current.userInterfaceIdiom == .phone && bounds.width - inset.left - w >= Self.padMargin {
            area = CGRect(x: inset.left, y: 0, width: w, height: bounds.height)
            let x = area.minX + w * Self.panelX / 320 + 4
            // right edge: the safe area, so that the Dynamic Island does not cut the frame
            padRect = CGRect(x: x, y: 60, width: bounds.width - max(inset.right, 20) - x, height: bounds.height - 60 - Self.padBottom)
        }
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        pad.isHidden = padRect == nil
        if let r = padRect { pad.path = UIBezierPath(roundedRect: r, cornerRadius: 14).cgPath }
        CATransaction.commit()
    }

    // The pad is clearly visible while the ball is not in play (it waits on the paddle at the start, after a lost life
    // and at the next level; also during the explosion and the level change: crack_ball_in_play) and while the game
    // is paused; in play it fades to a faint frame. The coconut game's buttons: bright until first used.
    private var padSteps = 0 // 50 Hz steps since the coconut game appeared
    private var padStrong = true
    private static let autoLaunch = 251 // coconut game: steps after which its buttons fade (like the ball's WaitBall)

    private func updatePad(steps: Int) {
        let paused = crack_paused(flow)
        if !coconutPad.isHidden {
            if !paused && padSteps < Self.autoLaunch { padSteps += steps }
            coconutPad.setStrong(paused || (!coconutPad.used && padSteps < Self.autoLaunch))
        }
        guard padRect != nil else { return }
        let strong = paused || !crack_ball_in_play(flow)
        if strong != padStrong { stylePad(strong: strong, animated: true) }
    }

    private func stylePad(strong: Bool, animated: Bool) {
        padStrong = strong
        CATransaction.begin()
        CATransaction.setDisableActions(!animated)
        CATransaction.setAnimationDuration(0.6)
        pad.fillColor = strong ? UIColor(white: 1, alpha: 0.28).cgColor : UIColor(white: 0, alpha: 0.12).cgColor
        pad.strokeColor = UIColor(white: 1, alpha: strong ? 0.95 : 0.25).cgColor
        pad.lineWidth = strong ? 3 : 1.5
        CATransaction.commit()
    }

    /// Touch position in the core's viewport.
    private func viewportPoint(_ t: UITouch) -> CGPoint {
        let p = t.location(in: self)
        return CGPoint(x: p.x - area.minX, y: p.y - area.minY)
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
        picture.frame = CGRect(x: area.minX + l.x, y: area.minY + l.y, width: Double(w / Int(max(f.xdiv, 1))) * l.scale, height: Double(h) * l.scale)
        CATransaction.commit()
    }

    // MARK: on-screen buttons (keys a phone does not have)

    private static func overlayButton(_ symbol: String, label: String) -> UIButton {
        var c = UIButton.Configuration.plain()
        c.image = UIImage(systemName: symbol, withConfiguration: UIImage.SymbolConfiguration(pointSize: 18, weight: .semibold))
        c.baseForegroundColor = UIColor(white: 1, alpha: 0.55)
        let b = UIButton(configuration: c)
        b.accessibilityLabel = label
        b.isHidden = true
        return b
    }

    private func tapKey(_ code: UInt32) {
        crack_key(flow, code, true, false)
        crack_key(flow, code, false, false)
    }

    /// Space in the game, P in the coconut game (there Space is a jump).
    private func togglePause() {
        tapKey(crack_screen(flow) == UInt32(CRACK_SCREEN_COCONUT) ? 0x70 : 0x20)
    }

    /// Auto-pause: pause key, unless already paused. Only the real game and the coconut game (not the demo). During a fade or explosion the core
    /// keeps the flag and pauses as soon as the ball is in play again. The player resumes with a tap or the button.
    private func pauseGame() {
        if inGame && !crack_paused(flow) { togglePause() }
        coconutPad.reset()
        draw() // the app switcher shows the paused picture
        updateButtons()
    }

    /// Esc in the game and the hall of fame, pause in the game only (the menu has no use for them on iOS: Esc would
    /// quit the desktop app, Space opens the hall of fame).
    private func updateButtons() {
        let screen = crack_screen(flow)
        let game = inGame
        escButton.isHidden = !(game || screen == UInt32(CRACK_SCREEN_HISCORE))
        let escOn = crack_esc_enabled(flow) // hall of fame: not while Herby walks in, the name is typed or he jumps away
        if escButton.isEnabled != escOn {
            escButton.isEnabled = escOn
            escButton.alpha = escOn ? 1 : 0.3
        }
        pauseButton.isHidden = !game
        let paused = game && crack_paused(flow)
        if paused != pauseShowsPlay { // play symbol while paused
            pauseShowsPlay = paused
            pauseButton.configuration?.image = UIImage(systemName: paused ? "play.fill" : "pause.fill",
                                                       withConfiguration: UIImage.SymbolConfiguration(pointSize: 18, weight: .semibold))
            pauseButton.accessibilityLabel = paused ? "Resume" : "Pause"
        }
        updateNameEntry()
    }

    // MARK: name entry (soft keyboard)
    // While the core waits for a new-high-score name (crack_name_entry: Herby stands in front of the list; after a
    // game or from the menu's test area) a hidden text field takes the keyboard; its characters go to the core as
    // ordinary key presses (the same path as a hardware keyboard). Return = Enter ends the name and the keyboard goes.
    // A tap on the picture brings it back if it was dismissed.
    private func updateNameEntry() {
        if crack_name_entry(flow) {
            if !nameEntry {
                nameEntry = true
                nameField.becomeFirstResponder()
            }
        } else {
            endNameEntry()
        }
    }

    fileprivate func endNameEntry() {
        guard nameEntry else { return }
        nameEntry = false
        nameField.resignFirstResponder()
        becomeFirstResponder() // hardware keyboard again
    }

    /// Both buttons in the top right corner of the safe area on every screen: X (end / close) in the corner, so it stays
    /// at the same place everywhere (the hall of fame shows only the X), pause left of it.
    private func layoutButtons() {
        let inset = window?.safeAreaInsets ?? safeAreaInsets
        let size: CGFloat = 44
        coconutPad.frame = bounds
        let s = min(bounds.width / 320, bounds.height / 256) // coconut picture: 320 x 256, centred
        let ccn = CGRect(x: (bounds.width - 320 * s) / 2, y: (bounds.height - 256 * s) / 2, width: 320 * s, height: 256 * s)
        coconutPad.layout(picture: ccn, inset: inset)
        escButton.frame = CGRect(x: bounds.width - inset.right - 4 - size, y: inset.top + 4, width: size, height: size)
        pauseButton.frame = escButton.frame.offsetBy(dx: -(size + 4), dy: 0)
    }

    // MARK: touch -> pointer moves + tap = click
    // A finger on the screen is the mouse pointer WITHOUT the button: the game reads a held button as "hold the ball"
    // (press freezes the waiting ball, release launches it, game.s WaitBall), so dragging with the button down would
    // leave the ball behind. A short tap is a click (button down + up): launch, laser shot, menu choice, skip intro.
    //
    // In the game the paddle moves RELATIVELY (crack_pointer_move, like the Amiga mouse counter): the finger can be
    // anywhere, so it neither covers the paddle nor has to go near the bottom edge (iOS home gesture); a tap does
    // not move the paddle. Other screens (menu, hall of fame) use the absolute position under the finger.
    //
    // Vertical drags that start on the hall of fame list (+ margin) scroll it (crack_drag_begin / crack_drag; other
    // screens ignore them); a flick keeps scrolling and slows down (momentum, applied per 50 Hz step).

    private var touchStart: (time: TimeInterval, at: CGPoint)?
    private var dragged = false
    private var lastMove: (time: TimeInterval, at: CGPoint)?
    private var velocity: CGFloat = 0 // points per second, vertical, while the finger moves
    private var fling: CGFloat = 0 // points per second after a flick
    private static let flingFriction: CGFloat = 0.95 // per 50 Hz step
    private static let flingMin: CGFloat = 30 // slower = stop
    private static let tapTime: TimeInterval = 0.3 // longer = not a tap
    private static let tapSlop: CGFloat = 10 // points; moved further = a drag, not a tap
    // paddle movement per finger movement (1 = same distance on screen); more with the pad: a full sweep must fit in it
    private var paddleGain: Double { padRect == nil ? 1.0 : 1.6 }

    /// The game (relative finger control, tap = button) or the coconut game (touches go to `coconutPad`).
    private var inGame: Bool {
        let s = crack_screen(flow)
        return s == UInt32(CRACK_SCREEN_GAME) || s == UInt32(CRACK_SCREEN_COCONUT)
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard touch == nil, let t = touches.first else { return }
        if let r = padRect, t.location(in: self).y > r.maxY { return } // too close to the bottom edge (see layoutArea)
        touch = t
        let p = viewportPoint(t)
        touchStart = (t.timestamp, p)
        lastMove = (t.timestamp, p)
        crack_drag_begin(flow, Double(p.x), Double(p.y)) // scrolls only when started on the hall of fame list
        dragged = false
        velocity = 0
        fling = 0 // a touch stops the momentum
        if !inGame { pointer(t) }
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let t = touch, touches.contains(t) else { return }
        let p = viewportPoint(t)
        if let m = lastMove {
            if inGame {
                crack_pointer_move(flow, Double(p.x - m.at.x) * paddleGain)
            } else {
                pointer(t)
            }
            crack_drag(flow, Double(p.y - m.at.y))
            let dt = t.timestamp - m.time
            if dt > 0 { velocity = 0.5 * velocity + 0.5 * (p.y - m.at.y) / CGFloat(dt) }
        }
        lastMove = (t.timestamp, p)
        if let s = touchStart, hypot(p.x - s.at.x, p.y - s.at.y) > Self.tapSlop {
            dragged = true
        }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let t = touch, touches.contains(t) else { return }
        if !inGame { pointer(t) }
        if let s = touchStart, !dragged, t.timestamp - s.time < Self.tapTime {
            if onStageColumn(viewportPoint(t)) { // menu: a tap on STAGE opens the stage picker instead of a click
                touch = nil
                touchStart = nil
                lastMove = nil
                showStagePicker()
                return
            }
            if nameEntry && !nameField.isFirstResponder { nameField.becomeFirstResponder() } // bring the keyboard back
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        }
        if dragged, let m = lastMove, t.timestamp - m.time < 0.1, abs(velocity) > Self.flingMin {
            fling = velocity // lifted while moving: a flick
        }
        touch = nil
        touchStart = nil
        lastMove = nil
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        touch = nil // no click
        touchStart = nil
        lastMove = nil
    }

    private func pointer(_ t: UITouch) {
        let p = viewportPoint(t)
        crack_pointer(flow, Double(p.x), Double(p.y))
    }

    // MARK: stage picker
    // The core only changes the stage letter while a mouse button is held on the STAGE column, which a finger cannot
    // do. A tap there opens a plain popup with A-O instead and sets the letter directly (crack_set_stage).

    /// Is this viewport point on the menu's STAGE column (x >= 205, y 40..<100 of the 320 x 200 picture)?
    private func onStageColumn(_ p: CGPoint) -> Bool {
        guard crack_screen(flow) == UInt32(CRACK_SCREEN_MENU) else { return false }
        let l = crack_layout(flow)
        guard l.scale > 0 else { return false }
        let x = (Double(p.x) - l.x) / l.scale, y = (Double(p.y) - l.y) / l.scale
        return x >= 205 && x < 320 && y >= 40 && y < 100
    }

    private func showStagePicker() {
        guard picker == nil else { return }
        let v = StagePicker(frame: bounds)
        v.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        v.onPick = { [weak self, weak v] n in
            v?.removeFromSuperview()
            self?.picker = nil
            self?.setStage(n)
        }
        v.onCancel = { [weak self, weak v] in
            v?.removeFromSuperview()
            self?.picker = nil
        }
        addSubview(v)
        picker = v
    }

    private func setStage(_ n: Int) { // n = 0 (A) ... 14 (O)
        crack_set_stage(flow, UInt32(65 + n))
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
            if let k = p.key, !k.modifierFlags.contains(.command), let code = Self.code(k) { // Cmd+key: left to the system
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
        case .keyboardLeftArrow: return UInt32(CRACK_KEY_LEFT)
        case .keyboardRightArrow: return UInt32(CRACK_KEY_RIGHT)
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

/// Plain popup: stage letters A-O in a 5 x 3 grid; tapping outside the box cancels.
private final class StagePicker: UIView {
    var onPick: ((Int) -> Void)?
    var onCancel: (() -> Void)?

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = UIColor(white: 0, alpha: 0.75)
        let box = UIView()
        box.backgroundColor = UIColor(white: 0.1, alpha: 1)
        box.layer.cornerRadius = 12
        box.layer.borderWidth = 2
        box.layer.borderColor = UIColor(white: 0.55, alpha: 1).cgColor
        box.translatesAutoresizingMaskIntoConstraints = false
        addSubview(box)

        let title = UILabel()
        title.text = "SELECT STAGE"
        title.textColor = UIColor(white: 0.8, alpha: 1)
        title.font = .monospacedSystemFont(ofSize: 16, weight: .regular)
        title.textAlignment = .center

        let rows = UIStackView()
        rows.axis = .vertical
        rows.spacing = 8
        for r in 0..<3 {
            let row = UIStackView()
            row.axis = .horizontal
            row.spacing = 8
            row.distribution = .fillEqually
            for c in 0..<5 {
                let n = r * 5 + c
                var cfg = UIButton.Configuration.filled()
                cfg.title = String(UnicodeScalar(UInt8(65 + n)))
                cfg.baseBackgroundColor = UIColor(white: 0.22, alpha: 1)
                cfg.baseForegroundColor = .white
                let b = UIButton(configuration: cfg)
                b.titleLabel?.font = .monospacedSystemFont(ofSize: 24, weight: .bold)
                b.widthAnchor.constraint(equalToConstant: 56).isActive = true
                b.heightAnchor.constraint(equalToConstant: 56).isActive = true
                b.addAction(UIAction { [weak self] _ in self?.onPick?(n) }, for: .touchUpInside)
                row.addArrangedSubview(b)
            }
            rows.addArrangedSubview(row)
        }
        let stack = UIStackView(arrangedSubviews: [title, rows])
        stack.axis = .vertical
        stack.spacing = 12
        stack.translatesAutoresizingMaskIntoConstraints = false
        box.addSubview(stack)
        NSLayoutConstraint.activate([
            box.centerXAnchor.constraint(equalTo: centerXAnchor),
            box.centerYAnchor.constraint(equalTo: centerYAnchor),
            stack.topAnchor.constraint(equalTo: box.topAnchor, constant: 14),
            stack.bottomAnchor.constraint(equalTo: box.bottomAnchor, constant: -14),
            stack.leadingAnchor.constraint(equalTo: box.leadingAnchor, constant: 14),
            stack.trailingAnchor.constraint(equalTo: box.trailingAnchor, constant: -14),
        ])
        addGestureRecognizer(UITapGestureRecognizer(target: self, action: #selector(tapped(_:))))
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    @objc private func tapped(_ g: UITapGestureRecognizer) {
        // buttons handle their own taps; this is the dimmed area around the box
        if let box = subviews.first, !box.frame.contains(g.location(in: self)) { onCancel?() }
    }
}

/// Invisible text field that only exists to bring up the soft keyboard: every typed character, Backspace and
/// Return is handed over as a core key code (letters as typed, CRACK_KEY_BACKSPACE, CRACK_KEY_ENTER).
private final class NameField: UITextField, UITextFieldDelegate {
    var onText: ((UInt32) -> Void)?

    override init(frame: CGRect) {
        super.init(frame: frame)
        autocapitalizationType = .allCharacters
        autocorrectionType = .no
        spellCheckingType = .no
        keyboardType = .asciiCapable
        returnKeyType = .done
        alpha = 0.01
        delegate = self
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    // A hardware keyboard: its letter presses pass this field on to GameView, which sends them to the core as keys.
    // Backspace and Return would go to the text system, which drops them on the empty field; key commands come
    // first, so both go to the core as keys too. (The soft keyboard does not use key commands: its keys arrive in
    // deleteBackward / textFieldShouldReturn below.)
    override var keyCommands: [UIKeyCommand]? {
        [UIKeyCommand(input: UIKeyCommand.inputDelete, modifierFlags: [], action: #selector(hardBackspace)),
         UIKeyCommand(input: "\r", modifierFlags: [], action: #selector(hardReturn))].map {
            $0.wantsPriorityOverSystemBehavior = true
            return $0
        }
    }

    @objc private func hardBackspace() { onText?(UInt32(CRACK_KEY_BACKSPACE)) }
    @objc private func hardReturn() { onText?(UInt32(CRACK_KEY_ENTER)) }

    override func insertText(_ text: String) { send(text) }

    override func deleteBackward() { onText?(UInt32(CRACK_KEY_BACKSPACE)) }

    private func send(_ text: String) {
        for u in text.unicodeScalars {
            if u == "\n" || u == "\r" { onText?(UInt32(CRACK_KEY_ENTER)) }
            else if u.value >= 0x20 { onText?(u.value) }
        }
    }

    // The iOS keyboard types through the text field's own editor, which does not call insertText above (that only
    // catches direct calls); the typed characters arrive here. The field itself stays empty.
    func textField(_ textField: UITextField, shouldChangeCharactersIn range: NSRange, replacementString string: String) -> Bool {
        if string.isEmpty && range.length > 0 { onText?(UInt32(CRACK_KEY_BACKSPACE)) } else { send(string) }
        return false
    }

    // Return: a UITextField reports it here, not through insertText
    func textFieldShouldReturn(_ textField: UITextField) -> Bool {
        onText?(UInt32(CRACK_KEY_ENTER))
        return false
    }
}
