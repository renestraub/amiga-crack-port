// On-screen buttons of the coconut game: hold left / right to walk (left half of the screen), jump (right half).
// A transparent view over the whole screen with multi-touch, so jumping works while walking. The touch zones are larger
// than the drawn buttons; touches that start in the bottom strip are ignored (home gesture, see GameView.layoutArea).
// Left and right are wide and apart so that two fingers can rest on them (René 2026-12-05): every finger counts on
// its own, the one pressed last decides the direction; lifting it hands over to the other one.
import UIKit

final class CoconutPad: UIView {
    /// -1 left, 0 stand, 1 right; called on changes only.
    var onDirection: ((Int) -> Void)?
    /// Once per tap.
    var onJump: (() -> Void)?
    /// The player has used a button since `reset`.
    private(set) var used = false

    private let left = CoconutPad.button("arrowtriangle.left.fill")
    private let right = CoconutPad.button("arrowtriangle.right.fill")
    private let jump = CoconutPad.button("arrow.up")
    private var walkTouches: [(touch: UITouch, dir: Int)] = [] // fingers on left / right, in press order
    private var direction = 0
    private var jumpTouches: Set<UITouch> = [] // fingers on jump: lit while held, like left / right
    private var strong = true
    private static let bottom: CGFloat = 60 // points kept free at the bottom edge
    private static let height: CGFloat = 120
    private static let gap: CGFloat = 4
    private static let walkWidth: CGFloat = 110 // left / right button
    private static let walkGap: CGFloat = 50 // between them: room for two fingers
    private static let edge: CGFloat = 16 // the buttons keep this far from the screen edge
    private static let hysteresis: CGFloat = 8 // the thumb must move this far beyond the middle to turn Herby

    override init(frame: CGRect) {
        super.init(frame: frame)
        isMultipleTouchEnabled = true
        [left, right, jump].forEach(addSubview)
        style(animated: false)
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    private static func button(_ symbol: String) -> UIImageView {
        let v = UIImageView(image: UIImage(systemName: symbol, withConfiguration: UIImage.SymbolConfiguration(pointSize: 30, weight: .bold)))
        v.contentMode = .center
        v.tintColor = .white
        v.layer.cornerRadius = 14
        v.layer.borderWidth = 2
        v.layer.borderColor = UIColor.white.cgColor
        return v
    }

    /// The buttons beside the picture (iPhone); over its lower corners where the margins are too narrow (iPad).
    func layout(picture: CGRect, inset: UIEdgeInsets) {
        let y = bounds.height - Self.bottom - Self.height
        let g = Self.gap
        let room = picture.minX - inset.left - 2 * g
        if room >= 100 {
            // the gap between left and right lies on the picture's left edge (right reaches over the picture); jump
            // mirrors left: the same distance from the right edge, the same size (René 2026-12-05)
            let w = min(Self.walkWidth, picture.minX - Self.walkGap / 2 - Self.edge)
            left.frame = CGRect(x: picture.minX - Self.walkGap / 2 - w, y: y, width: w, height: Self.height)
            right.frame = left.frame.offsetBy(dx: w + Self.walkGap, dy: 0)
            jump.frame = CGRect(x: picture.maxX + Self.walkGap / 2, y: y, width: w, height: Self.height)
        } else {
            let w = Self.walkWidth
            left.frame = CGRect(x: inset.left + 16, y: y, width: w, height: Self.height)
            right.frame = left.frame.offsetBy(dx: w + Self.walkGap, dy: 0)
            jump.frame = CGRect(x: bounds.width - inset.right - 16 - 1.5 * w, y: y, width: 1.5 * w, height: Self.height)
        }
    }

    /// Screen shown again or left: nothing held.
    func reset() {
        walkTouches = []
        jumpTouches = []
        set(0)
        style(animated: false)
        used = false
    }

    /// Clearly visible before the first use and while paused, then faint.
    func setStrong(_ s: Bool) {
        guard s != strong else { return }
        strong = s
        style(animated: true)
    }

    private func style(animated: Bool) {
        UIView.animate(withDuration: animated ? 0.6 : 0, delay: 0, options: .allowUserInteraction) { [self] in
            for v in [left, right, jump] {
                let on = (v === left && direction < 0) || (v === right && direction > 0) || (v === jump && !jumpTouches.isEmpty)
                v.backgroundColor = UIColor(white: on ? 0.8 : 0.3, alpha: on ? 0.5 : (strong ? 0.6 : 0.25))
                v.alpha = strong || on ? 1 : 0.55
            }
        }
    }

    private func set(_ d: Int) {
        guard d != direction else { return }
        direction = d
        onDirection?(d)
        style(animated: false)
    }

    /// The button under a finger: left / right of the middle between the two buttons; a finger that slides across
    /// must pass the middle by `hysteresis` to switch.
    private func zone(_ t: UITouch, was: Int) -> Int {
        let dx = t.location(in: self).x - (left.frame.maxX + right.frame.minX) / 2
        if was != 0 && abs(dx) <= Self.hysteresis { return was }
        return dx < 0 ? -1 : 1
    }

    private func updateWalk() { set(walkTouches.last?.dir ?? 0) }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        for t in touches {
            let p = t.location(in: self)
            if p.y > bounds.height - Self.bottom { continue }
            used = true
            if p.x >= bounds.midX {
                jumpTouches.insert(t)
                onJump?()
            } else {
                walkTouches.append((t, zone(t, was: 0)))
            }
        }
        updateWalk()
        style(animated: false)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        for k in walkTouches.indices where touches.contains(walkTouches[k].touch) {
            walkTouches[k].dir = zone(walkTouches[k].touch, was: walkTouches[k].dir)
        }
        updateWalk()
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        walkTouches.removeAll { touches.contains($0.touch) }
        let jumpWasOn = !jumpTouches.isEmpty
        jumpTouches.subtract(touches)
        updateWalk()
        if jumpWasOn && jumpTouches.isEmpty { style(animated: false) }
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touchesEnded(touches, with: event) }
}
