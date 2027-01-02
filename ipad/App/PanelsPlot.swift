// Drawing samples follow the same limited Hermite slopes and overlapping
// zones as core/tone.hpp. Pixel rendering stays in the shared C++ core.
enum CurvePlot {
    static func points(_ p: [[Double]]) -> [Double] {
        var slopes = [Double](repeating: 0, count: p.count)
        for i in 1..<p.count {
            let dx = p[i][0] - p[i-1][0]
            let next = (p[i][1] - p[i-1][1]) / dx
            if i == 1 { slopes[0] = next }
            else {
                let before = p[i-1][0] - p[i-2][0]
                let previous = slopes[i-1]
                let a = 2 * dx + before, b = dx + 2 * before
                slopes[i-1] = previous * next <= 0 ? 0 : (a+b) / (a/previous + b/next)
            }
            slopes[i] = next
        }
        var j = 0
        return (0...256).map { sample in
            let x = Double(sample) / 256
            while j+2 < p.count && x >= p[j+1][0] { j += 1 }
            let width = p[j+1][0] - p[j][0]
            let t = (x - p[j][0]) / width
            let delta = p[j+1][1] - p[j][1]
            let left = slopes[j] * width, right = slopes[j+1] * width
            let c = 3 * delta - 2 * left - right
            let d = left + right - 2 * delta
            return min(1, max(0, p[j][1] + t * (left + t * (c + t * d))))
        }
    }

    static func parametric(_ recipe: Recipe) -> [Double] {
        let edge = [0.0] + (0..<3).map { recipe["splits.\($0)"] / 100 } + [1.0]
        var samples = (0...256).map { Double($0) / 256 }
        for i in 0..<4 {
            let low = i == 0 ? 0 : (edge[i-1] + edge[i]) / 2
            let high = i == 3 ? 1 : (edge[i+1] + edge[i+2]) / 2
            let scale = 0.026 * recipe["parametric.\(i)"] * (high-low)
            for j in samples.indices {
                let t = min(1, max(0, (samples[j] - low) / (high - low)))
                let w = t * (1 - t)
                samples[j] += scale * w * w
            }
        }
        return samples
    }
}
