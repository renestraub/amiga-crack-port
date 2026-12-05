// Crack - iOS front end. The game (screens, logic, picture) is the C core (port/core, through ios/CrackCore/crack.h:
// `import CrackCore`);
// this app only adds the 50 Hz clock, the scaled picture, touch input and the hall of fame file (GameView.swift).
import SwiftUI

@main
struct CrackApp: App {
    var body: some Scene {
        WindowGroup {
            GameViewRepresentable()
                .ignoresSafeArea()
                .statusBarHidden(true)
                // no .persistentSystemOverlays(.hidden): hiding the home indicator may disable the deferral below
                .defersSystemGestures(on: .all) // edge swipes (home, control centre) need a second swipe: no accidental exit
        }
    }
}

struct GameViewRepresentable: UIViewRepresentable {
    func makeUIView(context: Context) -> GameView { GameView() }
    func updateUIView(_ view: GameView, context: Context) {}
}
