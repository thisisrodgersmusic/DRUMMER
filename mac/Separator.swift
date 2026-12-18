import AVFoundation
import CoreML

// External model contract: stereo float32 [1, 2, 352800], 44.1 kHz,
// input "mix", output "drums", same temporal alignment and amplitude.
enum Separator {
    enum Failure: Error { case format, cancelled, output }
    static let frames = 352800
    static let overlap = 44100
    static func run(_ input: AVAudioPCMBuffer, modelURL: URL, fast: Bool,
                    cancelled: () -> Bool, progress: (Double) -> Void) throws -> AVAudioPCMBuffer {
        guard input.format.sampleRate == 44100, input.format.channelCount == 2,
              let channels = input.floatChannelData,
              let result = AVAudioPCMBuffer(pcmFormat: input.format, frameCapacity: input.frameLength),
              let dest = result.floatChannelData else { throw Failure.format }
        let model = try MLModel(contentsOf: modelURL, configuration: MLModelConfiguration())
        let count = Int(input.frameLength)
        result.frameLength = input.frameLength
        for c in 0..<2 { dest[c].update(repeating: 0, count: count) }
        let hop = frames-overlap
        var starts = [0]
        while starts.last!+frames < count { starts.append(starts.last!+hop) }
        if fast && starts.count > 3 {
            // Prefer windows with high crest factor and pronounced energy changes.
            let ranked = starts.map { start -> (Int, Double) in
                var energy = 0.0, peak = 0.0, rise = 0.0, last = 0.0
                for i in stride(from: start, to: min(start+frames,count), by: 441) {
                    let v = Double(max(abs(channels[0][i]),abs(channels[1][i])))
                    rise += max(0,v-last)
                    last = v
                    peak = max(peak,v)
                    energy += v*v
                }
                return (start,peak*rise/(energy+0.00001))
            }
            starts = ranked.sorted { $0.1 > $1.1 }.prefix(3).map { $0.0 }.sorted()
        }
        let shape: [NSNumber] = [1,2,NSNumber(value: frames)]
        let tensor = try MLMultiArray(shape: shape, dataType: .float32)
        let provider = try MLDictionaryFeatureProvider(dictionary: ["mix": MLFeatureValue(multiArray: tensor)])
        for (index,start) in starts.enumerated() {
            if cancelled() { throw Failure.cancelled }
            try autoreleasepool {
                let n = min(frames,count-start)
                let ptr = tensor.dataPointer.assumingMemoryBound(to: Float.self)
                for c in 0..<2 {
                    let row = ptr.advanced(by: c*frames)
                    row.update(from: channels[c].advanced(by: start),count: n)
                    row.advanced(by: n).update(repeating: 0,count: frames-n)
                }
                let outputs = try model.prediction(from: provider)
                guard let y = outputs.featureValue(for: "drums")?.multiArrayValue,
                      y.shape == shape, y.dataType == .float32 else { throw Failure.output }
                let data = y.dataPointer.assumingMemoryBound(to: Float.self)
                let strideC = y.strides[1].intValue, strideT = y.strides[2].intValue
                for j in 0..<n {
                    var gain: Float = 1
                    if j < overlap && start > 0 {
                        gain = 0.5-0.5*cos(Float.pi*Float(j)/Float(overlap))
                    } else if j >= hop && start+frames < count {
                        gain = 0.5+0.5*cos(Float.pi*Float(j-hop)/Float(overlap))
                    }
                    for c in 0..<2 {
                        let value = data[c*strideC+j*strideT]
                        guard value.isFinite else { throw Failure.output }
                        dest[c][start+j] += gain*value
                    }
                }
            }
            progress(Double(index+1)/Double(starts.count))
        }
        return result
    }
}
