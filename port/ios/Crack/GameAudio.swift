// Sound output: an AVAudioEngine source node that pulls stereo samples from the C core's mixer (crack_audio_render,
// the same mixer as the desktop app: Paula-like effects + intro 2 music). crack_step feeds the mixer.
import AVFoundation
import CrackCore
import UIKit

final class GameAudio {
    private let engine = AVAudioEngine()
    private let handle: OpaquePointer
    private var observers: [NSObjectProtocol] = []

    init?(flow: OpaquePointer?) {
        let session = AVAudioSession.sharedInstance()
        // ambient: mixes with other apps' audio and follows the silent switch, like most games
        try? session.setCategory(.ambient, mode: .default)
        try? session.setActive(true)
        let rate = session.sampleRate > 0 ? session.sampleRate : 44100
        guard let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2), // float, two buffers
              let h = crack_audio_new(flow, rate)
        else { return nil }
        handle = h
        let node = AVAudioSourceNode(format: format) { _, _, frames, list -> OSStatus in
            let bufs = UnsafeMutableAudioBufferListPointer(list)
            guard bufs.count >= 2,
                  let l = bufs[0].mData?.assumingMemoryBound(to: Float.self),
                  let r = bufs[1].mData?.assumingMemoryBound(to: Float.self)
            else { return noErr }
            crack_audio_render(h, l, r, frames)
            return noErr
        }
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: format)
        start()
        // the engine stops on interruptions (call, Siri) and route changes: start it again
        let nc = NotificationCenter.default
        for name in [UIApplication.didBecomeActiveNotification, AVAudioSession.interruptionNotification, .AVAudioEngineConfigurationChange] {
            observers.append(nc.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in self?.start() })
        }
    }

    private func start() {
        guard !engine.isRunning else { return }
        do {
            try AVAudioSession.sharedInstance().setActive(true)
            try engine.start()
        } catch {
            print("audio not started: \(error)")
        }
    }

    deinit {
        observers.forEach(NotificationCenter.default.removeObserver)
        engine.stop()
        crack_audio_free(handle)
    }
}
