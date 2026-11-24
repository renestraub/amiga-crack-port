// On-screen buttons of the coconut game: hold left / right to walk (left half of the screen), jump (right half).
// A transparent view over the whole screen with multi-touch, so jumping works while walking. The touch zones are larger
// than the drawn buttons; touches that start in the bottom strip are ignored (home gesture, see GameView.layoutArea).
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
    private var walkTouch: UITouch?
    private var direction = 0
    private var strong = true
    private static let bottom: CGFloat = 60 // points kept free at the bottom edge
    private static let height: CGFloat = 120
    private static let gap: CGFloat = 4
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
            let w = (room - g) / 2
            left.frame = CGRect(x: inset.left + g, y: y, width: w, height: Self.height)
            right.frame = left.frame.offsetBy(dx: w + g, dy: 0)
            jump.frame = CGRect(x: picture.maxX + g, y: y, width: bounds.width - inset.right - picture.maxX - 2 * g, height: Self.height)
        } else {
            let w: CGFloat = 100
            left.frame = CGRect(x: inset.left + 16, y: y, width: w, height: Self.height)
            right.frame = left.frame.offsetBy(dx: w + g, dy: 0)
            jump.frame = CGRect(x: bounds.width - inset.right - 16 - 1.5 * w, y: y, width: 1.5 * w, height: Self.height)
        }
    }

    /// Screen shown again or left: nothing held.
    func reset() {
        walkTouch = nil
        set(0)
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
                let on = (v === left && direction < 0) || (v === right && direction > 0)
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

    private func walk(_ t: UITouch) {
        let dx = t.location(in: self).x - (left.frame.maxX + right.frame.minX) / 2
        if direction == 0 {
            set(dx < 0 ? -1 : 1)
        } else if abs(dx) > Self.hysteresis {
            set(dx < 0 ? -1 : 1)
        }
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        for t in touches {
            let p = t.location(in: self)
            if p.y > bounds.height - Self.bottom { continue }
            used = true
            if p.x >= bounds.midX {
                onJump?()
            } else if walkTouch == nil {
                walkTouch = t
                walk(t)
            }
        }
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let t = walkTouch, touches.contains(t) { walk(t) }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let t = walkTouch, touches.contains(t) {
            walkTouch = nil
            set(0)
        }
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touchesEnded(touches, with: event) }
}
