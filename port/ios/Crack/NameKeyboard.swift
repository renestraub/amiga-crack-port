// The hall of fame name entry's own keyboard (TODO, René 2026-11-26), instead of the system keyboard, which cannot be
// made smaller and covers about half of a landscape iPhone, Herby and the list included. Only the characters the core
// takes for a name (cg_hiscore.c name_glyph: A-Z, 0-9, '-', '.', space) plus Backspace and Return, QWERTY in four rows
// and a bottom row. Game style: the labels in the menu font (art/menu_font.png, from the core: crack_font_text) with its
// black outline and shadow, the menu's label colour, white while pressed (the menu's hover colour), scaled up by whole
// device pixels (sharp); dark keys in a dark box with a frame (black, the menu's value colour, black). Backspace repeats
// while held.
//
// v2 (René 2026-12-25, after a try on the iPhone: the keys of a band along the bottom were too small, above all in
// height): the keyboard fills the picture from below the sign Herby holds (y 57) to the bottom (y 198), with square
// keys, centred (x 23..297). The name is typed first and Herby only comes after Enter (cg_hiscore.c), so the keyboard
// may cover the list meanwhile. The Enter key is orange with a white arrow and ENTER, the one key that stands out. On
// an iPhone 17 a key is about 53 x 53 points.
//
// It is not the text field's inputView: iOS puts its own light keyboard backdrop behind every input view (iOS 26), which
// hides the picture. The hidden name field (GameView.swift NameField) gets an empty input view instead (no system
// keyboard) and shows this view over the picture while it has the focus; its keys take the field's way to the core
// (onText). A hardware keyboard keeps working (the field takes its keys as before); its first key hides this view
// for the name entry, a tap on the picture shows it again (v2, René 2026-12-27).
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
        row("ZXCVBNM", 3, from: 0.5)
        k.append(Key(code: UInt32(CRACK_KEY_BACKSPACE), label: "", x: 7.5, width: 2.5, row: 3))
        row("-.", 4, from: 0)
        k.append(Key(code: 0x20, label: "SPACE", x: 2, width: 5, row: 4))
        k.append(Key(code: UInt32(CRACK_KEY_ENTER), label: "", x: 7, width: 3, row: 4))
        return k
    }()

    private static let rows = 5, units: CGFloat = 10
    // the space between the frame and the keys, the keys' gap, the corners (picture pixels)
    private static let pad: CGFloat = 4, keyGap: CGFloat = 1, radius: CGFloat = 4
    // v2 (René 2026-12-25): the box in picture pixels (320 x 200): from below the sign (y 57) to the bottom (y 198),
    // square key units, centred (the name is typed before Herby comes: the list may be covered meanwhile)
    private static let box: CGRect = {
        let top: CGFloat = 57, bottom: CGFloat = 198
        let unit = (bottom - top - 2 * pad) / CGFloat(rows)
        let w = units * unit + 2 * pad
        return CGRect(x: (320 - w) / 2, y: top, width: w, height: bottom - top)
    }()
    // the Enter key stands out: the list's orange, a light border, a white arrow and ENTER
    // v2: every colour in CRT colours, as the frames (crack_crt_rgb, cg_crt.h)
    private static let enterRGB = crack_crt_rgb(0xDD6600), enterPressedRGB = crack_crt_rgb(0xFF9933)
    private static let boxAlpha: CGFloat = 200.0 / 255.0, keyAlpha: CGFloat = 225.0 / 255.0
    // the menu's text colours (art/menu_font.json): labels $C98, Backspace / Return as its values $ECA, pressed white
    // (the menu's hover colour)
    private static let labelRGB = crack_crt_rgb(0xCC9988), valueRGB = crack_crt_rgb(0xEECCAA), pressedRGB = crack_crt_rgb(0xFFFFFF)

    private var keyLayers: [CALayer] = []
    private var labelLayers: [CALayer] = []
    private var images: [(normal: CGImage?, pressed: CGImage?)] = []
    private var pressed: [ObjectIdentifier: Int] = [:] // touch -> key index
    private var repeatTimer: Timer?
    private let panel = CALayer() // the box: dims the picture behind and between the keys
    private let frameLines = [CALayer(), CALayer(), CALayer()] // black, the menu's value colour, black (thin)
    private var picPx: CGFloat = 2 // points per picture pixel (place)

    init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 100))
        isMultipleTouchEnabled = true
        isHidden = true
        backgroundColor = .clear
        panel.backgroundColor = UIColor(white: 0, alpha: Self.boxAlpha).cgColor
        layer.addSublayer(panel)
        for (i, l) in frameLines.enumerated() {
            l.borderColor = i == 1 ? Self.color(Self.valueRGB).cgColor : UIColor.black.cgColor
            layer.addSublayer(l)
        }
        for k in Self.keys {
            let key = CALayer()
            key.borderWidth = 1
            let label = CALayer()
            label.magnificationFilter = .nearest // sharp pixels
            label.minificationFilter = .nearest
            label.contentsGravity = .center
            key.addSublayer(label)
            layer.addSublayer(key)
            keyLayers.append(key)
            labelLayers.append(label)
            let enter = k.code == UInt32(CRACK_KEY_ENTER)
            let rgb = enter ? Self.pressedRGB : k.label.isEmpty ? Self.valueRGB : Self.labelRGB
            images.append((Self.image(k, rgb: rgb), Self.image(k, rgb: Self.pressedRGB)))
            style(keyLayers.count - 1, pressed: false)
        }
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    // MARK: size and layout
    // Everything in picture pixels (box, pad, keyGap, radius) times the points per picture pixel, so the keyboard
    // keeps its place in the picture on every screen (iPhone: about 2 points per pixel, iPad more).

    private static func color(_ rgb: UInt32) -> UIColor {
        UIColor(red: CGFloat(rgb >> 16 & 0xFF) / 255, green: CGFloat(rgb >> 8 & 0xFF) / 255, blue: CGFloat(rgb & 0xFF) / 255, alpha: 1)
    }

    /// Shows or hides the keyboard (the name field gains or loses the focus); hidden, nothing stays pressed.
    func show(_ on: Bool) {
        if !on {
            stopRepeat()
            for i in Set(pressed.values) { style(i, pressed: false) }
            pressed.removeAll()
        }
        isHidden = !on
    }

    /// Its frame over the picture (`picture`: the 320 x 200 hall of fame picture's frame in the game view), the box at
    /// picture pixels `box`. Called with every drawn picture: only a change lays it out again.
    func place(picture: CGRect) {
        guard picture.width > 0 else { return }
        let s = picture.width / 320
        let b = Self.box
        let f = CGRect(x: picture.minX + b.minX * s, y: picture.minY + b.minY * s, width: b.width * s, height: b.height * s)
        if f != frame || s != picPx {
            picPx = s
            frame = f
            setNeedsLayout()
        }
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        let s = picPx
        let scale = window?.screen.scale ?? UIScreen.main.scale
        func dev(_ v: CGFloat) -> CGFloat { (v * scale).rounded() / scale } // on device pixels
        let line = max(1 / scale, dev(s)) // one picture pixel
        let pad = Self.pad * s, gap = Self.keyGap * s
        let unit = (bounds.width - 2 * pad) / Self.units // one key unit incl. its gap
        let rowPitch = (bounds.height - 2 * pad) / CGFloat(Self.rows)
        // whole device pixels per font pixel: half a picture pixel (as the mock-up), at least one
        let px = max(1, Int((s * 0.5 * scale).rounded(.down)))
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        panel.frame = bounds
        panel.cornerRadius = Self.radius * s
        for (i, l) in frameLines.enumerated() {
            let inset = CGFloat(i) * line
            l.frame = bounds.insetBy(dx: inset, dy: inset)
            l.cornerRadius = max(0, Self.radius * s - inset)
            l.borderWidth = i == 2 ? max(1 / scale, dev(s / 2)) : line
        }
        for (i, k) in Self.keys.enumerated() {
            let x0 = dev(pad + k.x * unit + gap / 2), x1 = dev(pad + (k.x + k.width) * unit - gap / 2)
            let y0 = dev(pad + CGFloat(k.row) * rowPitch + gap / 2), y1 = dev(pad + CGFloat(k.row + 1) * rowPitch - gap / 2)
            let r = CGRect(x: x0, y: y0, width: x1 - x0, height: y1 - y0)
            keyLayers[i].frame = r
            keyLayers[i].cornerRadius = 2 * s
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
        if Self.keys[i].code == UInt32(CRACK_KEY_ENTER) {
            key.backgroundColor = Self.color(on ? Self.enterPressedRGB : Self.enterRGB).withAlphaComponent(0.92).cgColor
            key.borderColor = Self.color(Self.valueRGB).cgColor
        } else {
            key.backgroundColor = UIColor(white: on ? 0.55 : 0, alpha: on ? 0.95 : Self.keyAlpha).cgColor
            key.borderColor = UIColor(white: 1, alpha: on ? 0.8 : 0.24).cgColor
        }
        labelLayers[i].contents = on ? images[i].pressed : images[i].normal
        CATransaction.commit()
    }

    /// The key's label: its text in the menu font, or the icon; the letter in `rgb`, outline and shadow black.
    private static func image(_ k: Key, rgb: UInt32) -> CGImage? {
        let h = Int(crack_font_height())
        guard h > 0 else { return nil }
        var w: Int
        var mask: [UInt8]
        if k.code == UInt32(CRACK_KEY_ENTER) {   // the arrow, a gap, ENTER
            let (iw, im) = icon(returnIcon, height: h)
            let tw = Int("ENTER".withCString { crack_font_text($0, nil, 0, 0) })
            var tm = [UInt8](repeating: 0, count: max(tw, 0) * h)
            if tw > 0 { "ENTER".withCString { s in tm.withUnsafeMutableBufferPointer { _ = crack_font_text(s, $0.baseAddress, UInt32(tw), UInt32(h)) } } }
            let gap = 4
            w = iw + gap + max(tw, 0)
            mask = [UInt8](repeating: 0, count: w * h)
            for y in 0..<h {
                for x in 0..<iw { mask[y * w + x] = im[y * iw + x] }
                for x in 0..<max(tw, 0) { mask[y * w + iw + gap + x] = tm[y * tw + x] }
            }
        } else if k.label.isEmpty {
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
