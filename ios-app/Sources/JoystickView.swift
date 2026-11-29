import SwiftUI

// =============================================================================
// JoystickView.swift — Cần điều khiển đa chạm (Mode 2)
//   - Trái (holdY = true):  Y = Throttle (giữ mức ga khi thả tay), X = Yaw (tự hồi tâm)
//   - Phải (holdY = false): X = Roll, Y = Pitch (tự hồi tâm cả 2 trục)
// =============================================================================

struct JoystickView: View {
    let title: String
    let subtitle: String
    let accent: Color
    let holdY: Bool
    /// Giá trị chuẩn hóa: x ∈ [-1, +1], y ∈ [0, +1] nếu holdY = true, ngược lại [-1, +1]
    @Binding var xValue: Float
    @Binding var yValue: Float
    let onChange: (Float, Float) -> Void

    @State private var isDragging: Bool = false

    private let outerSize: CGFloat = 176
    private let knobSize: CGFloat = 62

    var body: some View {
        let maxRadius = (outerSize - knobSize) / 2.0
        let knobOffsetX = CGFloat(xValue) * maxRadius
        let knobOffsetY: CGFloat = holdY
            ? CGFloat(1.0 - 2.0 * yValue) * maxRadius   // y=0 -> bottom (+maxR), y=1 -> top (-maxR)
            : CGFloat(-yValue) * maxRadius              // y=+1 -> top (-maxR), y=-1 -> bottom (+maxR)

        VStack(spacing: 6) {
            ZStack {
                // Vòng nền Joystick
                Circle()
                    .fill(
                        RadialGradient(
                            colors: [Color.white.opacity(0.08), Color.black.opacity(0.55)],
                            center: .center,
                            startRadius: 10,
                            endRadius: outerSize / 2
                        )
                    )
                    .frame(width: outerSize, height: outerSize)
                    .overlay(
                        Circle()
                            .stroke(isDragging ? accent : Color.white.opacity(0.22), lineWidth: 2)
                    )

                // Thước chữ thập
                Path { path in
                    path.move(to: CGPoint(x: outerSize / 2, y: 14))
                    path.addLine(to: CGPoint(x: outerSize / 2, y: outerSize - 14))
                    path.move(to: CGPoint(x: 14, y: outerSize / 2))
                    path.addLine(to: CGPoint(x: outerSize - 14, y: outerSize / 2))
                }
                .stroke(Color.white.opacity(0.14), style: StrokeStyle(lineWidth: 1, dash: [4, 4]))
                .frame(width: outerSize, height: outerSize)

                // Vòng tròn giới hạn giữa
                Circle()
                    .stroke(Color.white.opacity(0.1), lineWidth: 1)
                    .frame(width: outerSize * 0.55, height: outerSize * 0.55)

                // Núm gạt (Knob)
                Circle()
                    .fill(
                        RadialGradient(
                            colors: [accent.opacity(0.95), accent.opacity(0.55)],
                            center: .topLeading,
                            startRadius: 4,
                            endRadius: knobSize / 2
                        )
                    )
                    .frame(width: knobSize, height: knobSize)
                    .overlay(
                        Circle()
                            .stroke(Color.white.opacity(0.85), lineWidth: 2)
                    )
                    .shadow(color: accent.opacity(isDragging ? 0.65 : 0.25), radius: isDragging ? 12 : 5)
                    .offset(x: knobOffsetX, y: knobOffsetY)
            }
            .contentShape(Circle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { value in
                        isDragging = true
                        let center = CGPoint(x: outerSize / 2, y: outerSize / 2)
                        var dx = value.location.x - center.x
                        var dy = value.location.y - center.y

                        if holdY {
                            // Giới hạn trong hình vuông/tròn tiện giữ ga chuẩn 0%..100%
                            dx = min(max(dx, -maxRadius), maxRadius)
                            dy = min(max(dy, -maxRadius), maxRadius)
                            let nx = Float(dx / maxRadius)
                            var ny = Float((maxRadius - dy) / (2.0 * maxRadius)) // 0..1
                            if ny < 0.04 { ny = 0.0 } // Snap sạch về 0% ga
                            let deadX: Float = abs(nx) < 0.08 ? 0.0 : nx
                            xValue = deadX
                            yValue = ny
                            onChange(deadX, ny)
                        } else {
                            let dist = hypot(dx, dy)
                            if dist > maxRadius {
                                dx = dx / dist * maxRadius
                                dy = dy / dist * maxRadius
                            }
                            let nx = Float(dx / maxRadius)
                            let ny = Float(-dy / maxRadius) // Kéo lên -> Pitch dương (hoặc tiến)
                            let deadX: Float = abs(nx) < 0.05 ? 0.0 : nx
                            let deadY: Float = abs(ny) < 0.05 ? 0.0 : ny
                            xValue = deadX
                            yValue = deadY
                            onChange(deadX, deadY)
                        }
                    }
                    .onEnded { _ in
                        isDragging = false
                        if holdY {
                            // Chỉ hồi tâm trục Yaw, giữ nguyên Throttle
                            xValue = 0.0
                            onChange(0.0, yValue)
                        } else {
                            // Hồi tâm cả Roll và Pitch về 0
                            xValue = 0.0
                            yValue = 0.0
                            onChange(0.0, 0.0)
                        }
                    }
            )

            Text(title)
                .font(.caption.bold())
                .foregroundColor(.white)
            Text(subtitle)
                .font(.caption2.monospaced())
                .foregroundColor(.gray)
        }
    }
}
