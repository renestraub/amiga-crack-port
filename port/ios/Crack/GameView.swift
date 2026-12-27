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
    private var touch: UITouch? // the touch that drives the pointer (the paddle finger)
    private var magnetTouch: UITouch? // item 50: the finger on the magnet zone, holds the button (arms the magnet)
    private var repress = false // re-press the held magnet button after the paddle finger's click (next step)
    private let magnetZone = CAShapeLayer() // item 50: where the second finger arms the magnet (only while the bonus is on)
    private let magnetLabel = CATextLayer()
    private let magnetPill = CALayer() // dark backing: the label stays readable over the picture
    private let padLabel = CATextLayer() // "Move Paddle", shown while the pad is bright
    private let padPill = CALayer()
    private var magnetShown = false
    private var magnetPressed = false
    private var zoneLaser = false // v2 (René 2026-12-24): the zone serves the laser ("Fire Laser"), not the magnet
    private var defaultsObserver: NSObjectProtocol?
    private var activeObserver: NSObjectProtocol?
    private var audio: GameAudio?
    private let escButton = GameView.overlayButton("xmark", label: "End") // Esc: end the game, close the hall of fame
    private let pauseButton = GameView.overlayButton("pause.fill", label: "Pause") // P in the game

    private let nameField = NameField() // hidden: brings up the soft keyboard for the hall of fame name entry
    private var nameEntry = false // the hall of fame shown now is a new-high-score name entry
    private var pauseShowsPlay = false
    private var picker: StagePicker?
    private var resignObserver: NSObjectProtocol?
    private var backgroundObserver: NSObjectProtocol? // item 24: the running game is saved when the app is left
    private var saveOnDisk = false // item 24: Store.game holds a save (deleted once the game runs on or ends)

    private static let frameTime = 0.02 // 50 Hz

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .black
        isMultipleTouchEnabled = true // the paddle finger + the magnet finger (item 50); other screens use the first only
        picture.magnificationFilter = .nearest // sharp Amiga pixels
        picture.minificationFilter = .nearest
        picture.masksToBounds = true // v2: slightly rounded corners on every screen (radius set with the frame, draw())
        picture.cornerCurve = .continuous
        layer.addSublayer(picture)
        pad.isHidden = true
        layer.addSublayer(pad)
        stylePad(strong: true, animated: false)
        magnetZone.opacity = 0
        for (l, p, text) in [(magnetLabel, magnetPill, "Arm\nMagnet"), (padLabel, padPill, "Move\nPaddle")] {
            l.string = text
            l.font = UIFont.systemFont(ofSize: Self.labelSize, weight: .semibold)
            l.fontSize = Self.labelSize
            l.alignmentMode = .center
            l.contentsScale = UIScreen.main.scale
            l.foregroundColor = UIColor(white: 1, alpha: 0.95).cgColor
            p.backgroundColor = UIColor(white: 0, alpha: 0.6).cgColor
            p.cornerRadius = 8
            p.addSublayer(l)
        }
        pad.addSublayer(padPill)
        magnetZone.addSublayer(magnetPill)
        layer.addSublayer(magnetZone)
        styleMagnet(animated: false)
        UserDefaults.standard.register(defaults: [Self.leftHandedKey: false])
        let seed = UInt32(truncatingIfNeeded: UInt64(Date().timeIntervalSince1970 * 1000))
        let start = Self.startScreen()
        let hiscore = Store.hallOfFame.load(), settings = Store.settings.load()
        // item 24: a game saved when the app was left last time: straight into it, paused (not with a --start argument)
        saveOnDisk = Store.game.exists
        if saveOnDisk && !ProcessInfo.processInfo.arguments.contains("--start"), let saved = Store.game.load() {
            let f = withOptionalCString(hiscore) { h in withOptionalCString(settings) { s in
                crack_new(seed, UInt32(CRACK_START_GAME), h, s) } }
            let ok = saved.withUnsafeBytes { b in
                crack_restore(f, b.bindMemory(to: UInt8.self).baseAddress, UInt32(b.count), Self.buildText) }
            if ok {
                crack_hold(f) // a tap continues
                flow = f
            } else { // another build, damaged: dropped silently
                crack_free(f)
                Store.game.remove()
                saveOnDisk = false
            }
        }
        if flow == nil {
            flow = withOptionalCString(hiscore) { h in withOptionalCString(settings) { s in crack_new(seed, start, h, s) } }
            // v2: a name entry left unfinished last time: straight back into it, the letters typed so far restored
            if Store.entry.exists && !ProcessInfo.processInfo.arguments.contains("--start") {
                if let data = Store.entry.load(),
                   let e = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                   let score = e["score"] as? Int, let name = e["name"] as? String,
                   crack_resume_entry(flow, Int32(clamping: score), name) {
                    // resumed; the file goes once Enter stored the list (or is written again if the app is left)
                } else {
                    Store.entry.remove() // damaged, or the score no longer makes the list
                }
            }
        }
        audio = GameAudio(flow: flow)
        escButton.addAction(UIAction { [weak self] _ in self?.endTapped() }, for: .touchUpInside)
        pauseButton.addAction(UIAction { [weak self] _ in self?.togglePause() }, for: .touchUpInside)
        addSubview(escButton)
        addSubview(pauseButton)
        nameField.frame = CGRect(x: -100, y: -100, width: 1, height: 1) // off screen, but not hidden (it must be able to focus)
        nameField.onText = { [weak self] code in
            self?.tapKey(code)
            if code == UInt32(CRACK_KEY_ENTER) { self?.endNameEntry() } // Enter ends the name (and the keyboard)
        }
        addSubview(nameField)
        addSubview(nameField.keyboard) // the name keyboard over the picture (shown while the field has the focus)
        // pause the game when the app stops being active (app switcher, call, control centre, lock)
        resignObserver = NotificationCenter.default.addObserver(forName: UIApplication.willResignActiveNotification, object: nil,
                                                               queue: .main) { [weak self] _ in
            self?.pauseGame()
            self?.saveGame()
        }
        // item 24: iOS may end the app in the background: save the game again there (the latest paused state)
        backgroundObserver = NotificationCenter.default.addObserver(forName: UIApplication.didEnterBackgroundNotification,
                                                                    object: nil, queue: .main) { [weak self] _ in self?.saveGame() }
        // the left-handed switch (Settings app, Settings.bundle) can change while the app is in the background
        defaultsObserver = NotificationCenter.default.addObserver(forName: UserDefaults.didChangeNotification, object: nil,
                                                                  queue: .main) { [weak self] _ in self?.setNeedsLayout() }
        activeObserver = NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification, object: nil,
                                                                queue: .main) { [weak self] _ in self?.setNeedsLayout() }
        updateButtons()
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    /// First screen: intro 2, or `--start menu|game|demo|hiscore|hiscore-demo` as launch argument (like the desktop app;
    /// `xcrun simctl launch <device> <bundle id> --start demo`, or the Xcode scheme's arguments).
    private static func startScreen() -> UInt32 {
        let args = ProcessInfo.processInfo.arguments
        guard let i = args.firstIndex(of: "--start"), i + 1 < args.count else { return UInt32(CRACK_START_INTRO2) }
        switch args[i + 1] {
        case "intro2": return UInt32(CRACK_START_INTRO2)
        case "menu": return UInt32(CRACK_START_MENU)
        case "game": return UInt32(CRACK_START_GAME)
        case "demo": return UInt32(CRACK_START_DEMO)
        case "hiscore": return UInt32(CRACK_START_HISCORE)
        case "hiscore-demo": return UInt32(CRACK_START_HISCORE_DEMO)
        default: return UInt32(CRACK_START_INTRO2)
        }
    }

    deinit {
        for o in [resignObserver, backgroundObserver, defaultsObserver, activeObserver] { if let o { NotificationCenter.default.removeObserver(o) } }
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
        // a fixed 60 Hz: a ProMotion iPad would else run up to 120 Hz and change the rate during play (the ball was
        // not smooth there); an iPhone app is held to 60 Hz anyway (no CADisableMinimumFrameDurationOnPhone)
        l.preferredFrameRateRange = CAFrameRateRange(minimum: 60, maximum: 60, preferred: 60)
        l.add(to: .main, forMode: .common)
        link = l
        last = 0
        becomeFirstResponder() // hardware keyboard
    }

    @objc private func tick(_ link: CADisplayLink) {
        let now = link.targetTimestamp // when this picture is shown (timestamp: the refresh before it)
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
            var screen = inGame ? crack_screen(flow) : nil
            if screen == UInt32(CRACK_SCREEN_GAME) && !crack_play_field(flow) { screen = nil }
            if screen != gameLayout { // entering / leaving the game: other picture position
                gameLayout = screen
                setNeedsLayout()
                layoutIfNeeded()
            }
            draw()
            updateButtons()
            updatePad(steps: n)
            updateMagnet()
        } else if crack_screen(flow) == UInt32(CRACK_SCREEN_GAME) {
            draw() // item 40: in the game every display frame, the moving objects in between two steps
        }
    }

    /// Test: launch argument `--magnet`: cheat mode (key C) at every game start and the hold bonus always on (key M
    /// whenever it is off in play: after a lost life or another bonus), to try the magnet zone without a keyboard
    /// (`make ios-run DEVICE=1 START="game --magnet"`).
    private let magnetArg = ProcessInfo.processInfo.arguments.contains("--magnet")
    private var magnetCheat = false // cheat mode switched on in this game (C toggles it)
    /// Test: launch argument `--name-entry` (with `--start menu`): taps the menu's test area once, which opens the
    /// new-high-score name entry, to see the name keyboard without playing (`make ios-run START="menu --name-entry"`).
    private var nameEntryArg = ProcessInfo.processInfo.arguments.contains("--name-entry")

    private func step() {
        if magnetArg {
            if !inGame {
                magnetCheat = false
            } else if crack_play_field(flow) {
                if !magnetCheat { magnetCheat = true; tapKey(UInt32(Character("c").asciiValue!)) }
                if !crack_magnet_on(flow) { tapKey(UInt32(Character("m").asciiValue!)) } // ignored outside play
            }
        }
        if fling != 0 {
            if crack_screen(flow) == UInt32(CRACK_SCREEN_HISCORE) && abs(fling) > Self.flingMin {
                crack_drag(flow, Double(fling) * Self.frameTime)
                fling *= Self.flingFriction
            } else {
                fling = 0
            }
        }
        crack_step(flow)
        if nameEntryArg && crack_screen(flow) == UInt32(CRACK_SCREEN_MENU) { // test: tap the menu's test area once
            nameEntryArg = false
            let l = crack_layout(flow)
            crack_pointer(flow, l.x + 36 * l.scale, l.y + 40 * l.scale) // the top left Herby
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        }
        if picker != nil && crack_screen(flow) != UInt32(CRACK_SCREEN_MENU) { closeStagePicker() } // the menu went idle
        if repress { // the paddle finger clicked while the magnet finger holds the button: hold it again
            repress = false
            if magnetTouch != nil { crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true) }
        }
        if let s = crack_take_saved(flow) {
            Store.hallOfFame.save(String(cString: s))
            crack_string_free(s)
            Store.entry.remove() // v2: a resumed name entry is done
        }
        if let s = crack_take_settings(flow) {
            Store.settings.save(String(cString: s))
            crack_string_free(s)
        }
        // item 24: the save is stale once the game runs on (the pause ended, the continue prompt counts) or ends
        if saveOnDisk && (!crack_can_snapshot(flow) || !crack_paused(flow)) {
            Store.game.remove()
            saveOnDisk = false
        }
    }

    // MARK: save and resume (item 24)

    /// The app's version and build and the executable's date: a save of another build is refused (crack_restore).
    private static let buildText: String = {
        let info = Bundle.main.infoDictionary
        let version = info?["CFBundleShortVersionString"] as? String ?? "?"
        let build = info?["CFBundleVersion"] as? String ?? "?"
        let date = (try? Bundle.main.executableURL?.resourceValues(forKeys: [.contentModificationDateKey]))?
            .contentModificationDate?.timeIntervalSince1970 ?? 0
        return "\(version) (\(build)) \(Int64(date))"
    }()

    /// Leaving the app: the running game (paused by pauseGame) into Store.game; no game: no save. v2: during a
    /// hall-of-fame name entry its score and the letters so far into Store.entry (resumed at the next start).
    private func saveGame() {
        var score: Int32 = 0
        var name = [CChar](repeating: 0, count: 9)
        if crack_entry_state(flow, &score, &name),
           let data = try? JSONSerialization.data(withJSONObject: ["score": Int(score), "name": String(cString: name)]) {
            Store.entry.save(data)
        }
        var n: UInt32 = 0
        if let p = crack_snapshot(flow, Self.buildText, &n) {
            Store.game.save(Data(bytes: p, count: Int(n)))
            crack_snapshot_free(p)
            saveOnDisk = true
        } else if saveOnDisk {
            Store.game.remove()
            saveOnDisk = false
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
    // gesture), so touches starting below the pad are ignored, which teaches the thumb to stay higher. Other screens
    // show the picture centred and have no pad.
    //
    // iPad (no free margin beside the picture): the picture stays centred at full size, the pad and the magnet zone
    // are drawn over it, at the same places as on the phone (score panel, left frame), where the thumbs rest when
    // holding the iPad with both hands; they start just below the SCORE label. Over the light stone of the score
    // panel the pad's bright style is dark with a thick white frame (stylePad).
    //
    // Item 50: the other side holds the magnet zone, shown only while the hold bonus is on (crack_magnet_on): the
    // left margin and the left frame (power tower). Left-handed (Settings app): mirrored, the picture at the right,
    // the paddle pad on the left strip, the magnet zone over the score panel. Without a pad (a phone too narrow for
    // one) a second finger anywhere arms the magnet.
    private var gameLayout: UInt32? // the game screen that is laid out (CRACK_SCREEN_GAME)
    private var area = CGRect.zero // the part of the view that the core's viewport covers
    private var padRect: CGRect? // nil = no pad
    private var magnetRect: CGRect? // nil = no magnet zone (no pad): a second finger anywhere
    private static let padBottom: CGFloat = 60 // points kept free at the bottom edge
    private static let padTop: CGFloat = 60
    private static let cornerShare: CGFloat = 0.03 // v2: the picture's corner radius as a share of its height
    private static let padMargin: CGFloat = 80 // a pad needs this much free width beside the picture
    private static let panelX: CGFloat = 220 // score panel: left edge in the 320 pixel wide picture
    private static let frameLeft: CGFloat = 31 // the left frame (power tower + bamboo) in the 320 pixel wide picture
    private static let ipadPadTop: CGFloat = 130 // iPad: pad + magnet zone start just below the SCORE label (rows ..127)
    static let leftHandedKey = "left_handed" // Settings.bundle
    private var leftHanded: Bool { UserDefaults.standard.bool(forKey: Self.leftHandedKey) }

    private func layoutArea() {
        area = bounds
        padRect = nil
        magnetRect = nil
        let inset = window?.safeAreaInsets ?? safeAreaInsets
        let w = bounds.height * 320 / 200
        let left = leftHanded
        let h = bounds.height - Self.padTop - Self.padBottom
        let game = gameLayout == UInt32(CRACK_SCREEN_GAME)
        let phone = UIDevice.current.userInterfaceIdiom == .phone
        if game && !phone {
            // iPad: the picture as the core lays it out (centred, 320 x 200 lores pixels), the strips over it
            let s = min(bounds.width / 320, bounds.height / 200)
            let pic = CGRect(x: (bounds.width - 320 * s) / 2, y: (bounds.height - 200 * s) / 2, width: 320 * s, height: 200 * s)
            let top = pic.minY + s * Self.ipadPadTop
            let bottom = min(pic.maxY - 8, bounds.height - Self.padBottom)
            let px = pic.minX + s * Self.panelX + 4
            let panel = CGRect(x: px, y: top, width: pic.maxX - 8 - px, height: bottom - top)
            let strip = CGRect(x: pic.minX + 8, y: top, width: s * Self.frameLeft - 4 - 8, height: bottom - top)
            padRect = left ? strip : panel
            magnetRect = left ? panel : strip
        } else if game && phone && bounds.width - (left ? inset.right : inset.left) - w >= Self.padMargin {
            area = CGRect(x: left ? bounds.width - inset.right - w : inset.left, y: 0, width: w, height: bounds.height)
            // the strip at the score panel: to the safe area, so that the Dynamic Island does not cut the frame
            let px = area.minX + w * Self.panelX / 320 + 4
            let panel = CGRect(x: px, y: Self.padTop, width: bounds.width - max(inset.right, 20) - px, height: h)
            // the strip at the left frame: from just inside the safe area (past the Dynamic Island) over the tower
            let lx = max(inset.left - 8, 8)
            let strip = CGRect(x: lx, y: Self.padTop, width: area.minX + w * Self.frameLeft / 320 - 4 - lx, height: h)
            padRect = left ? strip : panel
            magnetRect = left ? panel : strip
        }
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        pad.isHidden = padRect == nil
        if let r = padRect {
            pad.path = UIBezierPath(roundedRect: r, cornerRadius: 14).cgPath
            placeLabel(padPill, padLabel, in: r)
        }
        if let r = magnetRect {
            magnetZone.path = UIBezierPath(roundedRect: r, cornerRadius: 14).cgPath
            placeLabel(magnetPill, magnetLabel, in: r)
        }
        magnetZone.isHidden = magnetRect == nil
        CATransaction.commit()
    }

    // The zones' labels: two lines in a dark pill near the zone's bottom (the Dynamic Island sits at the middle of the
    // phone's edge), larger on the iPad.
    private static let labelSize: CGFloat = UIDevice.current.userInterfaceIdiom == .phone ? 13 : 17

    private func placeLabel(_ pill: CALayer, _ label: CATextLayer, in r: CGRect) {
        // smaller in a narrow strip (iPad portrait: the left frame is ~69 pt wide): a word is about 3.6 font sizes
        let size = max(11, min(Self.labelSize, ((r.width - 16) / 3.6).rounded(.down)))
        label.font = UIFont.systemFont(ofSize: size, weight: .semibold)
        label.fontSize = size
        let lh = (size * 1.25).rounded(), pw = min(r.width - 8, size * 5), ph = 2 * lh + 8
        pill.frame = CGRect(x: r.midX - pw / 2, y: r.maxY - ph - 10, width: pw, height: ph)
        label.frame = CGRect(x: 0, y: 4, width: pw, height: ph - 8)
    }

    // The pad's and the magnet zone's look (one style for both): bright while the ball is not in play or the game is
    // paused (thick white frame; on the phone's black margin a white fill, over the iPad's picture a dark one), faint
    // in play. iPad: the light stone under the zones hides a white fill.
    private func zoneStyle(_ zone: CAShapeLayer, strong: Bool) {
        let over = UIDevice.current.userInterfaceIdiom != .phone
        zone.fillColor = (over ? UIColor(white: 0, alpha: strong ? 0.5 : 0.12)
                               : UIColor(white: strong ? 1 : 0, alpha: strong ? 0.28 : 0.12)).cgColor
        zone.strokeColor = UIColor(white: 1, alpha: strong ? 0.95 : over ? 0.4 : 0.25).cgColor
        zone.lineWidth = strong ? (over ? 4 : 3) : 1.5
    }

    // Item 50: the magnet zone appears (fades in) while the hold bonus is on, and is bright while its finger is down.
    // v2 (René 2026-12-24): also while the laser bonus is on, as "Fire Laser": the finger resting there holds the button,
    // the laser fires on (the two bonuses are never on together: catching one ends the other).
    private func updateMagnet() {
        let laser = inGame && crack_laser_on(flow)
        let on = laser || (inGame && crack_magnet_on(flow))
        let pressed = magnetTouch != nil
        if on && laser != zoneLaser {
            zoneLaser = laser
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            magnetLabel.string = laser ? "Fire\nLaser" : "Arm\nMagnet"
            CATransaction.commit()
            styleMagnet(animated: false)
        }
        guard on != magnetShown || pressed != magnetPressed else { return }
        magnetShown = on
        magnetPressed = pressed
        styleMagnet(animated: true)
    }

    private func styleMagnet(animated: Bool) {
        CATransaction.begin()
        CATransaction.setDisableActions(!animated)
        CATransaction.setAnimationDuration(0.3)
        magnetZone.opacity = magnetShown ? 1 : 0
        // as the pad; held: bright, filled blue (the magnet is armed) or orange (the laser fires)
        zoneStyle(magnetZone, strong: padStrong || magnetPressed)
        if magnetPressed {
            magnetZone.fillColor = (zoneLaser ? UIColor(red: 1, green: 0.6, blue: 0.2, alpha: 0.45)
                                              : UIColor(red: 0.45, green: 0.7, blue: 1, alpha: 0.45)).cgColor
        }
        CATransaction.commit()
    }

    // The pad is clearly visible while the ball is not in play (it waits on the paddle at the start, after a lost life
    // and at the next level; also during the explosion and the level change: crack_ball_in_play) and while the game
    // is paused; in play it fades to a faint frame.
    private var padStrong = true

    private func updatePad(steps: Int) {
        let paused = crack_paused(flow)
        guard padRect != nil else { return }
        let strong = paused || !crack_ball_in_play(flow)
        if strong != padStrong { stylePad(strong: strong, animated: true) }
    }

    private func stylePad(strong: Bool, animated: Bool) {
        padStrong = strong
        CATransaction.begin()
        CATransaction.setDisableActions(!animated)
        CATransaction.setAnimationDuration(0.6)
        zoneStyle(pad, strong: strong)
        padPill.opacity = strong ? 1 : 0
        CATransaction.commit()
        styleMagnet(animated: animated) // follows the pad's state
    }

    /// Touch position in the core's viewport.
    private func viewportPoint(_ t: UITouch) -> CGPoint {
        let p = t.location(in: self)
        return CGPoint(x: p.x - area.minX, y: p.y - area.minY)
    }

    private func draw() {
        // item 40: a = how far the display is from the last step to the next (0..256)
        let f = crack_frame_at(flow, Int32(min(256, max(0, (behind / Self.frameTime * 256).rounded()))))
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
        picture.cornerRadius = picture.frame.height * Self.cornerShare // scales with the picture (about 12 pt on a phone)
        CATransaction.commit()
        if crack_screen(flow) == UInt32(CRACK_SCREEN_HISCORE) { nameField.keyboard.place(picture: picture.frame) } // v2: the name keyboard sits in the picture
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

    /// The X: Esc (end the game, close the hall of fame or a menu page); in the demo a click, which ends it (the core keeps Esc off in
    /// the demo: any button ends it, back to the menu; v2, René 2026-12-25).
    private func endTapped() {
        if crack_screen(flow) == UInt32(CRACK_SCREEN_DEMO) {
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        } else {
            tapKey(UInt32(CRACK_KEY_ESCAPE))
        }
    }

    /// P: pause in the game (v2, René 2026-12-23: Space is the mouse button now).
    private func togglePause() {
        tapKey(0x70)
    }

    /// Auto-pause: pause key, unless already paused. Only the real game (not the demo). During a fade or explosion the core
    /// keeps the flag and pauses as soon as the ball is in play again. The player resumes with a tap or the button.
    private func pauseGame() {
        if inGame && !crack_paused(flow) { togglePause() }
        draw() // the app switcher shows the paused picture
        updateButtons()
    }

    /// Esc in the game, the demo (v2: ends it), the hall of fame and the menu's pages ABOUT / HOW TO PLAY (v2, René
    /// 2026-12-27: closes them), pause in the game only (the menu has no use for them: Esc does nothing there).
    private func updateButtons() {
        let screen = crack_screen(flow)
        let game = inGame
        let demo = screen == UInt32(CRACK_SCREEN_DEMO)
        escButton.isHidden = !(game || demo || screen == UInt32(CRACK_SCREEN_HISCORE) || crack_page(flow))
        let escOn = demo || crack_esc_enabled(flow) // hall of fame: not while Herby walks in, the name is typed or he jumps away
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
    // game or from the menu's test area) a hidden text field takes the keyboard (v2: the game's own name keyboard,
    // NameKeyboard.swift, instead of the system one); its characters go to the core as ordinary key presses (the same path as a hardware keyboard). Return = Enter ends the name and the keyboard goes.
    // A tap on the picture brings it back if it was dismissed. v2 (René 2026-12-27): the first key from a hardware
    // keyboard hides it for this name entry (a tap brings it back); a connected keyboard alone does not, since it may
    // be folded back behind the iPad, unused, and iOS cannot tell.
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
    // v2 (René 2026-12-21): while a ball waits on the paddle for the launch (crack_aiming: the aim pointer swings),
    // the paddle finger IS the held button, as the mouse button: touching freezes the aim, the paddle still follows
    // the finger, lifting launches (however long it was down). A finger already down when the ball came to wait
    // does not count; not while paused (a tap resumes as before).
    //
    // Item 50, the hold (magnet) bonus: it catches only while the button is held. While the bonus is on, a second
    // finger resting on the magnet zone (layoutArea; no zone: anywhere) holds the button: the paddle's ends pulse, a ball
    // meeting the paddle is caught; a tap (either finger) launches it. Lifting the magnet finger does not launch.
    //
    // Vertical drags that start on the hall of fame list (+ margin) scroll it (crack_drag_begin / crack_drag; other
    // screens ignore them); a flick keeps scrolling and slows down (momentum, applied per 50 Hz step).

    private var touchStart: (time: TimeInterval, at: CGPoint)?
    private var dragged = false
    private var aimPress = false // the paddle finger holds the button for the launch (crack_aiming)
    private var stoppedFling = false // the touch stopped the list's momentum: its tap is no click (v2: a click closes)
    private var lastMove: (time: TimeInterval, at: CGPoint)?
    private var velocity: CGFloat = 0 // points per second, vertical, while the finger moves
    private var fling: CGFloat = 0 // points per second after a flick
    private static let flingFriction: CGFloat = 0.95 // per 50 Hz step
    private static let flingMin: CGFloat = 30 // slower = stop
    private static let tapTime: TimeInterval = 0.3 // longer = not a tap
    private static let tapSlop: CGFloat = 10 // points; moved further = a drag, not a tap
    // paddle movement per finger movement (1 = same distance on screen); more with the pad: a full sweep of the play
    // field (180 pixels) takes about 3/4 of the pad's width (1.6 with the right-handed pad at the score panel), at
    // most 2.4 (the left-handed pad is narrower; the finger may move on past it). iPad: a fixed finger travel for a
    // full sweep (ipadSweep points, about 3 cm), whatever the size and orientation (11" landscape: gain about 4.2)
    private static let ipadSweep: CGFloat = 160
    private var paddleGain: Double {
        guard let r = padRect else { return 1.0 }
        if UIDevice.current.userInterfaceIdiom != .phone {
            let sweep = 180 * min(bounds.width / 320, bounds.height / 200) // the play field's width on screen
            return Double(max(1.0, sweep / Self.ipadSweep))
        }
        return Double(min(2.4, max(1.6, area.width * 180 / 320 / (0.74 * r.width))))
    }

    /// The game (relative finger control, tap = button).
    private var inGame: Bool {
        crack_screen(flow) == UInt32(CRACK_SCREEN_GAME)
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        for t in touches {
            if let r = padRect, t.location(in: self).y > r.maxY { continue } // too close to the bottom edge (see layoutArea)
            if magnetTouch == nil && magnetShown && isMagnetTouch(t) {
                // item 50: the magnet finger holds the button while it rests (the magnet catches only then); a short
                // touch is a click, as with the mouse (launches a waiting or caught ball)
                magnetTouch = t
                crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
                updateMagnet()
                continue
            }
            if touch == nil { beginTouch(t) }
        }
    }

    /// Item 50: a touch on the magnet zone; without a zone (no pad) a second finger anywhere.
    private func isMagnetTouch(_ t: UITouch) -> Bool {
        guard inGame else { return false }
        if let r = magnetRect { return r.contains(t.location(in: self)) }
        return touch != nil
    }

    private func endMagnetTouch(_ touches: Set<UITouch>) {
        guard let m = magnetTouch, touches.contains(m) else { return }
        magnetTouch = nil
        repress = false
        crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        updateMagnet()
    }

    private func beginTouch(_ t: UITouch) {
        touch = t
        let p = viewportPoint(t)
        touchStart = (t.timestamp, p)
        lastMove = (t.timestamp, p)
        crack_drag_begin(flow, Double(p.x), Double(p.y)) // scrolls only when started on the hall of fame list
        dragged = false
        velocity = 0
        stoppedFling = fling != 0
        fling = 0 // a touch stops the momentum
        if !inGame { pointer(t) }
        if inGame && !crack_paused(flow) && crack_aiming(flow) {
            aimPress = true
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true) // the aim stops
        }
    }

    /// The paddle finger lifts after holding the button for the launch: let go of it (the ball leaves).
    private func endAimPress() {
        aimPress = false
        crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
        // item 50: the magnet finger still holds the button: hold it again after the next step
        if magnetTouch != nil { repress = true }
        touch = nil
        touchStart = nil
        lastMove = nil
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
        endMagnetTouch(touches)
        guard let t = touch, touches.contains(t) else { return }
        if !inGame { pointer(t) }
        if aimPress { endAimPress(); return }
        if let s = touchStart, !dragged, t.timestamp - s.time < Self.tapTime {
            if onStageColumn(viewportPoint(t)) { // menu: a tap on STAGE opens the stage picker instead of a click
                touch = nil
                touchStart = nil
                lastMove = nil
                showStagePicker()
                return
            }
            if nameEntry { nameField.showKeyboard() } // bring the keyboard back (dismissed, or hidden by a hardware key)
            if stoppedFling { // hall of fame: the tap only stopped the scrolling list (a click would close it)
                touch = nil
                touchStart = nil
                lastMove = nil
                return
            }
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), true)
            crack_button(flow, UInt32(CRACK_BUTTON_LEFT), false)
            // item 50: the magnet finger still holds the button: the click released it (so that it launches a caught
            // ball); hold it again after the next step
            if magnetTouch != nil { repress = true }
        }
        if dragged, let m = lastMove, t.timestamp - m.time < 0.1, abs(velocity) > Self.flingMin {
            fling = velocity // lifted while moving: a flick
        }
        touch = nil
        touchStart = nil
        lastMove = nil
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        endMagnetTouch(touches) // lets go of the button
        guard let t = touch, touches.contains(t) else { return }
        if aimPress { endAimPress(); return } // the button must go up: the core launches then (no press without)
        touch = nil // no click
        touchStart = nil
        lastMove = nil
    }

    private func pointer(_ t: UITouch) {
        let p = viewportPoint(t)
        crack_pointer(flow, Double(p.x), Double(p.y))
    }

    // MARK: stage picker
    // The core only changes the stage letter while a mouse button is held on the STAGE line, which a finger cannot
    // do. A tap there opens a plain popup with A-G instead and sets the letter directly (crack_set_stage).

    /// Is this viewport point on the menu's STAGE letter (its ink + one pixel of the 320 x 200 picture, port/core/cg_menu.c
    /// cg_menu_value_at)? The previous / next buttons step the letter as a click (crack_menu_button); the label and the
    /// gaps do nothing (v2, René 2026-12-25).
    private func onStageColumn(_ p: CGPoint) -> Bool {
        guard crack_screen(flow) == UInt32(CRACK_SCREEN_MENU) else { return false }
        let l = crack_layout(flow)
        guard l.scale > 0 else { return false }
        let x = (Double(p.x) - l.x) / l.scale, y = (Double(p.y) - l.y) / l.scale
        return crack_menu_stage_value(flow, x, y)
    }

    private func showStagePicker() {
        guard picker == nil else { return }
        let v = StagePicker(frame: bounds)
        v.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        v.onPick = { [weak self] n in
            self?.closeStagePicker()
            self?.setStage(n)
        }
        v.onCancel = { [weak self] in self?.closeStagePicker() }
        clearTouch()
        addSubview(v)
        picker = v
    }

    /// Removes the picker. The finger state is cleared too: a touch the view has lost track of would block every
    /// later touch (touchesBegan takes a new finger only while `touch` is nil), so the menu would freeze.
    private func closeStagePicker() {
        picker?.removeFromSuperview()
        picker = nil
        clearTouch()
    }

    private func clearTouch() {
        touch = nil
        touchStart = nil
        lastMove = nil
        dragged = false
    }

    private func setStage(_ n: Int) { // n = 0 (A) ... 6 (G)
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
                if nameEntry && down { nameField.hardwareKey() } // typed on a hardware keyboard: no own keyboard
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

/// A C string for an optional Swift string (nil stays NULL).
private func withOptionalCString<R>(_ s: String?, _ body: (UnsafePointer<CChar>?) -> R) -> R {
    guard let s = s else { return body(nil) }
    return s.withCString { body($0) }
}

/// A JSON text from the core, as a file in the app's Application Support folder.
struct JSONFile {
    let name: String, what: String

    private var url: URL? {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?
            .appendingPathComponent(name)
    }

    func load() -> String? {
        guard let u = url else { return nil }
        return try? String(contentsOf: u, encoding: .utf8)
    }

    func save(_ json: String) {
        guard let u = url else { return }
        do {
            try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true)
            try json.write(to: u, atomically: true, encoding: .utf8)
        } catch {
            print("\(what) not saved: \(error)")
        }
    }
}

/// A binary file in the app's Application Support folder (item 24: the saved game).
struct DataFile {
    let name: String, what: String

    private var url: URL? {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?
            .appendingPathComponent(name)
    }

    var exists: Bool { url.map { FileManager.default.fileExists(atPath: $0.path) } ?? false }

    func load() -> Data? {
        guard let u = url else { return nil }
        return try? Data(contentsOf: u)
    }

    func save(_ data: Data) {
        guard let u = url else { return }
        do {
            try FileManager.default.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true)
            try data.write(to: u, options: .atomic)
        } catch {
            print("\(what) not saved: \(error)")
        }
    }

    func remove() {
        guard let u = url else { return }
        try? FileManager.default.removeItem(at: u)
    }
}

/// The files the app stores.
enum Store {
    /// The hall of fame list.
    static let hallOfFame = JSONFile(name: "hiscore.json", what: "hall of fame")
    /// v2: the menu's settings (stage, difficulty, music, effects; the left-handed switch stays in UserDefaults).
    static let settings = JSONFile(name: "settings.json", what: "settings")
    /// v2 item 24: the game running when the app was left (crack_snapshot), for the next start.
    static let game = DataFile(name: "game.save", what: "game")
    /// v2: a hall-of-fame name entry left unfinished ({"score": shown score, "name": the letters so far}), resumed at
    /// the next start (crack_resume_entry); removed once Enter stored the list.
    static let entry = DataFile(name: "entry.json", what: "name entry")
}

/// Plain popup: stage letters A-G, 4 + 3; tapping outside the box cancels.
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
        rows.alignment = .center
        for r in 0..<2 {
            let row = UIStackView()
            row.axis = .horizontal
            row.spacing = 8
            for n in (r * 4)..<min(r * 4 + 4, 7) {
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

    // The picker keeps its touches: passed on (UIView's default) they reached the menu behind it, and a tap that closed
    // the picker took the view out before its end or cancel arrived, so the menu kept a finger that never lifted and
    // ignored every later touch (the menu froze).
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {}

    @objc private func tapped(_ g: UITapGestureRecognizer) {
        // buttons handle their own taps; this is the dimmed area around the box
        if let box = subviews.first, !box.frame.contains(g.location(in: self)) { onCancel?() }
    }
}

/// Invisible text field that only exists to bring up the soft keyboard: every typed character, Backspace and
/// Return is handed over as a core key code (letters as typed, CRACK_KEY_BACKSPACE, CRACK_KEY_ENTER).
/// v2 (René 2026-11-26): the soft keyboard is the game's own, smaller one (NameKeyboard.swift) with only the keys a
/// name can use, shown over the game view (GameView adds it) while the field has the focus; its keys take the same way.
/// The field's input view is empty: no system keyboard.
private final class NameField: UITextField, UITextFieldDelegate {
    var onText: ((UInt32) -> Void)?
    let keyboard = NameKeyboard()
    private var hardware = false // a hardware key was typed in this name entry: the own keyboard stays hidden

    @discardableResult override func becomeFirstResponder() -> Bool {
        let ok = super.becomeFirstResponder()
        updateKeyboard()
        return ok
    }

    @discardableResult override func resignFirstResponder() -> Bool {
        let ok = super.resignFirstResponder()
        hardware = false // the next name entry starts with the own keyboard
        updateKeyboard()
        return ok
    }

    /// A key from a hardware keyboard: the own keyboard goes (the field keeps the focus and takes the keys).
    func hardwareKey() {
        hardware = true
        updateKeyboard()
    }

    /// A tap on the picture: the own keyboard again (focus back if it was dismissed).
    func showKeyboard() {
        hardware = false
        if isFirstResponder { updateKeyboard() } else { becomeFirstResponder() }
    }

    private func updateKeyboard() { keyboard.show(isFirstResponder && !hardware) }

    override init(frame: CGRect) {
        super.init(frame: frame)
        autocapitalizationType = .allCharacters
        autocorrectionType = .no
        spellCheckingType = .no
        keyboardType = .asciiCapable
        returnKeyType = .done
        alpha = 0.01
        delegate = self
        keyboard.onKey = { [weak self] code in self?.onText?(code) }
        inputView = UIView(frame: .zero) // no system keyboard
        inputAssistantItem.leadingBarButtonGroups = [] // iPad: no shortcut bar (undo, paste)
        inputAssistantItem.trailingBarButtonGroups = []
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

    @objc private func hardBackspace() {
        hardwareKey()
        onText?(UInt32(CRACK_KEY_BACKSPACE))
    }

    @objc private func hardReturn() {
        hardwareKey()
        onText?(UInt32(CRACK_KEY_ENTER))
    }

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
