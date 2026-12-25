// The hall of fame name entry's own keyboard (TODO, René 2026-11-26), instead of the system keyboard, which cannot be
// made smaller and covers about half of a landscape iPhone, Herby and the list included. Only the characters the core
// takes for a name (cg_hiscore.c name_glyph: A-Z, 0-9, '-', '.', space) plus Backspace and Return, QWERTY in four short
// rows and a bottom row, at about half the system keyboard's height. Game style: the labels in the menu font
// (art/menu_font.png, from the core: crack_font_text) with its black outline and shadow, the menu's label colour, white
// while pressed (the menu's hover colour), scaled up by whole device pixels (sharp); dark, see-through keys on a dark,
// see-through band. Backspace repeats while held.
//
// It is not the text field's inputView: iOS puts its own light keyboard backdrop behind every input view (iOS 26), which
// hides the picture. The hidden name field (GameView.swift NameField) gets an empty input view instead (no system
// keyboard) and shows this view over the bottom of the game view while it has the focus; its keys take the field's way
// to the core (onText). A hardware keyboard keeps working (the field takes its keys as before).
import CrackCore
import UIKit

final class NameKeyboard: UIView {
    /// A key: a character (sent as its code), CRACK_KEY_BACKSPACE or CRACK_KEY_ENTER.
    var onKey: ((UInt32) -> Void)?

    private struct Key {
        let code: UInt32
        let label: String // menu font text; "" = an icon (Backspace, Return)
        let x: CGFloat, width: CGFloat // in key units (a row is 10 units wide)
        let row: Int
    }

    private static let keys: [Key] = {
        var k: [Key] = []
        func row(_ chars: String, _ r: Int, from x0: CGFloat) {
            for (i, c) in chars.enumerated() {
                k.append(Key(code: c.unicodeScalars.first!.value, label: String(c), x: x0 + CGFloat(i), width: 1, row: r))
            }
        }
        row("1234567890", 0, from: 0)
        row("QWERTYUIOP", 1, from: 0)
        row("ASDFGHJKL", 2, from: 0.5)
        row("ZXCVBNM", 3, from: 1)
        k.append(Key(code: UInt32(CRACK_KEY_BACKSPACE), label: "", x: 8, width: 2, row: 3))
        row("-.", 4, from: 1)
        k.append(Key(code: 0x20, label: "SPACE", x: 3, width: 5, row: 4))
        k.append(Key(code: UInt32(CRACK_KEY_ENTER), label: "", x: 8, width: 2, row: 4))
        return k
    }()

    private static let rows = 5
    // the menu's text colours (art/menu_font.json): labels $C98, Backspace / Return as its values $ECA, pressed white
    // (the menu's hover colour)
    private static let labelRGB: UInt32 = 0xCC9988, valueRGB: UInt32 = 0xEECCAA, pressedRGB: UInt32 = 0xFFFFFF

    private var keyLayers: [CALayer] = []
    private var labelLayers: [CALayer] = []
    private var images: [(normal: CGImage?, pressed: CGImage?)] = []
    private var pressed: [ObjectIdentifier: Int] = [:] // touch -> key index
    private var repeatTimer: Timer?

    init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 100))
        isMultipleTouchEnabled = true
        isHidden = true
        backgroundColor = UIColor(white: 0, alpha: 0.55)
        for k in Self.keys {
            let key = CALayer()
            key.cornerRadius = 4
            key.borderWidth = 1
            let label = CALayer()
            label.magnificationFilter = .nearest // sharp pixels
            label.minificationFilter = .nearest
            label.contentsGravity = .center
            key.addSublayer(label)
            layer.addSublayer(key)
            keyLayers.append(key)
            labelLayers.append(label)
            let rgb = k.label.isEmpty ? Self.valueRGB : Self.labelRGB
            images.append((Self.image(k, rgb: rgb), Self.image(k, rgb: Self.pressedRGB)))
            style(keyLayers.count - 1, pressed: false)
        }
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    // MARK: size and layout
    // A landscape iPhone (compact height) is the critical case: about 100 points (the system keyboard about 200), so
    // the picture keeps its top ~150 of 200 rows (Herby stands at the list, rows ~60..135). Larger screens: larger
    // keys, still well below the picture's middle. Keys at most maxKeyWidth wide (centred), so they stay key-shaped.

    private var compactHeight: Bool { (superview?.bounds.height ?? UIScreen.main.bounds.height) < 500 }
    private var phone: Bool { UIDevice.current.userInterfaceIdiom == .phone }
    private var rowHeight: CGFloat { compactHeight ? 17 : phone ? 30 : 34 }
    private var gap: CGFloat { compactHeight ? 2 : 4 }
    private var maxKeyWidth: CGFloat { phone ? 60 : 76 }
    private var padTop: CGFloat { compactHeight ? 4 : 8 }

    /// Shows or hides the keyboard (the name field gains or loses the focus); hidden, nothing stays pressed.
    func show(_ on: Bool) {
        if !on {
            stopRepeat()
            for i in Set(pressed.values) { style(i, pressed: false) }
            pressed.removeAll()
        }
        isHidden = !on
    }

    /// Its frame at the bottom of the game view (`bounds`, safe area `inset`): the keys above the home indicator, less
    /// a little (the system keyboard's keys also come close to it).
    func place(in bounds: CGRect, inset: UIEdgeInsets) {
        let keys = padTop + CGFloat(Self.rows) * rowHeight + CGFloat(Self.rows - 1) * gap + 4
        let h = keys + max(4, inset.bottom - 12)
        frame = CGRect(x: bounds.minX, y: bounds.maxY - h, width: bounds.width, height: h)
        setNeedsLayout()
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        let inset = safeAreaInsets
        let avail = bounds.width - max(inset.left, 8) - max(inset.right, 8)
        let unit = min(maxKeyWidth, (avail - 9 * gap) / 10) + gap // one key unit incl. its gap
        let left = (bounds.width - (10 * unit - gap)) / 2
        let scale = window?.screen.scale ?? UIScreen.main.scale
        let fontH = CGFloat(max(crack_font_height(), 1))
        // whole device pixels per font pixel: the label's cell (13 rows; the letters 10 + outline) about 85 % of the key
        let px = max(1, Int((rowHeight * 0.85 * scale / fontH).rounded(.down)))
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        for (i, k) in Self.keys.enumerated() {
            let x = ((left + k.x * unit) * scale).rounded() / scale // on device pixels, as the label inside
            let r = CGRect(x: x, y: padTop + CGFloat(k.row) * (rowHeight + gap),
                           width: ((k.width * unit - gap) * scale).rounded() / scale, height: rowHeight)
            keyLayers[i].frame = r
            let l = labelLayers[i]
            l.contentsScale = scale / CGFloat(px)
            if let img = images[i].normal {
                let s = CGSize(width: CGFloat(img.width * px) / scale, height: CGFloat(img.height * px) / scale)
                // whole device pixels for the origin too: every font pixel the same size
                let ox = ((r.width - s.width) / 2 * scale).rounded(.down) / scale
                let oy = ((r.height - s.height) / 2 * scale).rounded(.down) / scale
                l.frame = CGRect(x: ox, y: oy, width: s.width, height: s.height)
            }
        }
        CATransaction.commit()
    }

    // MARK: drawing

    private func style(_ i: Int, pressed on: Bool) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        let key = keyLayers[i]
        key.backgroundColor = UIColor(white: on ? 0.55 : 0.16, alpha: on ? 0.9 : 0.7).cgColor
        key.borderColor = UIColor(white: 1, alpha: on ? 0.8 : 0.18).cgColor
        labelLayers[i].contents = on ? images[i].pressed : images[i].normal
        CATransaction.commit()
    }

    /// The key's label: its text in the menu font, or the icon; the letter in `rgb`, outline and shadow black.
    private static func image(_ k: Key, rgb: UInt32) -> CGImage? {
        let h = Int(crack_font_height())
        guard h > 0 else { return nil }
        var w: Int
        var mask: [UInt8]
        if k.label.isEmpty {
            (w, mask) = icon(k.code == UInt32(CRACK_KEY_BACKSPACE) ? backspaceIcon : returnIcon, height: h)
        } else {
            w = Int(k.label.withCString { crack_font_text($0, nil, 0, 0) })
            guard w > 0 else { return nil }
            mask = [UInt8](repeating: 0, count: w * h)
            k.label.withCString { s in mask.withUnsafeMutableBufferPointer { _ = crack_font_text(s, $0.baseAddress, UInt32(w), UInt32(h)) } }
        }
        // premultiplied ARGB words (little-endian): the letter and black opaque, the rest clear
        let pixels = mask.map { $0 == 2 ? 0xFF00_0000 | rgb : $0 == 1 ? 0xFF00_0000 : UInt32(0) }
        let data = pixels.withUnsafeBufferPointer { Data(buffer: $0) } as CFData
        guard let provider = CGDataProvider(data: data) else { return nil }
        return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4,
                       space: CGColorSpace(name: CGColorSpace.sRGB)!,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }

    // The icons as the Amiga keyboard shows them (the font has no such glyphs): Backspace a left arrow, Return a
    // hooked arrow; '#' = letter, as tall as the font's letters (rows 1..10 of the 13-row cell).
    private static let backspaceIcon = [
        "",
        "...##.........",
        "..###.........",
        ".###..........",
        "##############",
        "##############",
        ".###..........",
        "..###.........",
        "...##.........",
        "",
    ]
    private static let returnIcon = [
        "............##",
        "............##",
        "...##.......##",
        "..###.......##",
        ".###........##",
        "##############",
        "##############",
        ".###..........",
        "..###.........",
        "...##.........",
    ]

    /// An icon as a font mask: a 1-pixel border, the letter (2) from row 1, then the outline (8 neighbours) and the
    /// shadow (letter + outline 1 px right and down) in black (1), as the menu font.
    private static func icon(_ rows: [String], height h: Int) -> (Int, [UInt8]) {
        let iw = rows.map(\.count).max() ?? 0
        let w = iw + 3 // outline left, outline + shadow right
        var letter = [Bool](repeating: false, count: w * h)
        for (y, row) in rows.enumerated() where y + 1 < h {
            for (x, c) in row.enumerated() where c == "#" { letter[(y + 1) * w + x + 1] = true }
        }
        func at(_ x: Int, _ y: Int) -> Bool { x >= 0 && y >= 0 && x < w && y < h && letter[y * w + x] }
        var outline = [Bool](repeating: false, count: w * h)
        for y in 0..<h {
            for x in 0..<w where !letter[y * w + x] {
                outline[y * w + x] = (-1...1).contains { dy in (-1...1).contains { dx in at(x + dx, y + dy) } }
            }
        }
        var mask = [UInt8](repeating: 0, count: w * h)
        for y in 0..<h {
            for x in 0..<w {
                let i = y * w + x
                let near = x > 0 && y > 0 && (letter[i - w - 1] || outline[i - w - 1])
                if letter[i] { mask[i] = 2 } else if outline[i] || near { mask[i] = 1 }
            }
        }
        return (w, mask)
    }

    // MARK: touches
    // A key goes to the core when its finger lifts (the finger may slide to another key first), Backspace at once and
    // then repeated while held. A touch between keys takes the nearest one.

    private func key(at p: CGPoint) -> Int? {
        var best: (i: Int, d: CGFloat)?
        for (i, l) in keyLayers.enumerated() {
            let r = l.frame
            let dx = max(r.minX - p.x, 0, p.x - r.maxX), dy = max(r.minY - p.y, 0, p.y - r.maxY)
            let d = dx * dx + dy * dy
            if best == nil || d < best!.d { best = (i, d) }
        }
        guard let b = best, b.d < 30 * 30 else { return nil }
        return b.i
    }

    private func isPressed(_ i: Int) -> Bool { pressed.values.contains(i) }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        for t in touches {
            guard let i = key(at: t.location(in: self)) else { continue }
            pressed[ObjectIdentifier(t)] = i
            style(i, pressed: true)
            if Self.keys[i].code == UInt32(CRACK_KEY_BACKSPACE) { startRepeat() }
        }
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        for t in touches {
            let id = ObjectIdentifier(t)
            guard let old = pressed[id], let i = key(at: t.location(in: self)), i != old else { continue }
            pressed[id] = i
            if !isPressed(old) { style(old, pressed: false) }
            style(i, pressed: true)
            if Self.keys[old].code == UInt32(CRACK_KEY_BACKSPACE) { stopRepeat() }
        }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        finish(touches, send: true)
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        finish(touches, send: false)
    }

    private func finish(_ touches: Set<UITouch>, send: Bool) {
        for t in touches {
            guard let i = pressed.removeValue(forKey: ObjectIdentifier(t)) else { continue }
            if !isPressed(i) { style(i, pressed: false) }
            let code = Self.keys[i].code
            if code == UInt32(CRACK_KEY_BACKSPACE) {
                stopRepeat() // sent when pressed
            } else if send {
                onKey?(code)
            }
        }
    }

    private func startRepeat() {
        onKey?(UInt32(CRACK_KEY_BACKSPACE))
        repeatTimer?.invalidate()
        repeatTimer = Timer.scheduledTimer(withTimeInterval: 0.45, repeats: false) { [weak self] _ in
            self?.repeatTimer = Timer.scheduledTimer(withTimeInterval: 0.09, repeats: true) { [weak self] _ in
                self?.onKey?(UInt32(CRACK_KEY_BACKSPACE))
            }
        }
    }

    private func stopRepeat() {
        repeatTimer?.invalidate()
        repeatTimer = nil
    }
}
