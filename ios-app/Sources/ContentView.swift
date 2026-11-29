import SwiftUI

// =============================================================================
// ContentView.swift — Giao diện Buồng Lái DroneTapBay (iOS Landscape HUD)
// =============================================================================

struct ContentView: View {
    @EnvironmentObject var drone: UdpDroneClient

    @State private var leftX: Float = 0.0       // Yaw (-1..+1)
    @State private var leftY: Float = 0.0       // Throttle (0..1)
    @State private var rightX: Float = 0.0      // Roll (-1..+1)
    @State private var rightY: Float = 0.0      // Pitch (-1..+1)
    @State private var showPidSheet: Bool = false

    private let maxAngleDeg: Float = 25.0
    private let maxYawDps: Float = 150.0

    var body: some View {
        ZStack {
            LinearGradient(
                colors: [Color(red: 0.05, green: 0.07, blue: 0.12), Color(red: 0.02, green: 0.03, blue: 0.06)],
                startPoint: .top,
                endPoint: .bottom
            )
            .ignoresSafeArea()

            VStack(spacing: 8) {
                topTelemetryBar
                statusBanner
                Spacer(minLength: 2)

                HStack(alignment: .center, spacing: 12) {
                    // LEFT STICK: Throttle (Hold) + Yaw (Spring)
                    JoystickView(
                        title: "GA / XOAY (MODE 2)",
                        subtitle: String(format: "THR %4dµs · YAW %+.0f°/s", Int(drone.throttle), drone.yawDps),
                        accent: .cyan,
                        holdY: true,
                        xValue: $leftX,
                        yValue: $leftY
                    ) { yawNorm, thrNorm in
                        let thrUs = 1000.0 + thrNorm * 1000.0
                        let yawRate = -yawNorm * maxYawDps // Kéo trái -> Yaw (+) theo quy ước UAV
                        drone.updateLeftStick(throttleUs: thrUs, yawRate: yawRate)
                    }

                    Spacer(minLength: 4)

                    // CENTER HUD: Attitude + 4 Motor Bars + Quick Zero Throttle
                    centerTelemetryPanel

                    Spacer(minLength: 4)

                    // RIGHT STICK: Roll + Pitch (Spring)
                    JoystickView(
                        title: "NGHIÊNG / TIẾN LÙI",
                        subtitle: String(format: "R %+.1f° · P %+.1f°", drone.rollDeg, drone.pitchDeg),
                        accent: .orange,
                        holdY: false,
                        xValue: $rightX,
                        yValue: $rightY
                    ) { rollNorm, pitchNorm in
                        let roll = rollNorm * maxAngleDeg
                        let pitch = -pitchNorm * maxAngleDeg // Kéo lên -> Chúi mũi bay tới (Pitch âm)
                        drone.updateRightStick(roll: roll, pitch: pitch)
                    }
                }
                .padding(.horizontal, 12)

                Spacer(minLength: 2)
            }
            .padding(.vertical, 8)
            .padding(.horizontal, 8)
        }
        .sheet(isPresented: $showPidSheet) {
            PidTuningView()
                .environmentObject(drone)
        }
        .onChange(of: drone.emergencyStop) { isStop in
            if isStop {
                leftY = 0.0
                leftX = 0.0
                rightX = 0.0
                rightY = 0.0
            }
        }
    }

    // MARK: - Top Telemetry & Action Bar

    private var topTelemetryBar: some View {
        HStack(spacing: 10) {
            // Link Status + Real-time UDP RTT Ping
            HStack(spacing: 6) {
                Circle()
                    .fill(drone.isConnected ? Color.green : Color.red)
                    .frame(width: 9, height: 9)
                Text(drone.isConnected ? "UDP 50Hz" : "MẤT SÓNG")
                    .font(.caption.bold().monospaced())
                    .foregroundColor(drone.isConnected ? .green : .red)
                if let rtt = drone.rttMs {
                    Text("\(rtt)ms")
                        .font(.caption2.bold().monospaced())
                        .padding(.horizontal, 6)
                        .padding(.vertical, 2)
                        .background(rtt < 25 ? Color.green.opacity(0.2) : Color.orange.opacity(0.25))
                        .foregroundColor(rtt < 25 ? .green : .orange)
                        .cornerRadius(4)
                }
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 6)
            .background(Color.white.opacity(0.07))
            .cornerRadius(8)

            // Flight State Badge
            Text(drone.telemetry.stateName)
                .font(.caption.bold().monospaced())
                .padding(.horizontal, 10)
                .padding(.vertical, 6)
                .background(stateColor.opacity(0.25))
                .foregroundColor(stateColor)
                .overlay(RoundedRectangle(cornerRadius: 8).stroke(stateColor.opacity(0.7), lineWidth: 1))
                .cornerRadius(8)

            Spacer()

            // Mode Toggle (STABILIZE / ACRO)
            Button {
                drone.toggleMode()
            } label: {
                Text(drone.acroMode ? "ACRO" : "STAB")
                    .font(.caption.bold().monospaced())
                    .padding(.horizontal, 10)
                    .padding(.vertical, 7)
                    .background(drone.acroMode ? Color.purple.opacity(0.4) : Color.blue.opacity(0.3))
                    .foregroundColor(.white)
                    .cornerRadius(8)
            }

            // PID Tuning Button
            Button {
                drone.requestPid()
                showPidSheet = true
            } label: {
                Label("PID", systemImage: "slider.horizontal.3")
                    .font(.caption.bold())
                    .padding(.horizontal, 10)
                    .padding(.vertical, 7)
                    .background(Color.white.opacity(0.12))
                    .foregroundColor(.white)
                    .cornerRadius(8)
            }

            // ARM / DISARM Button
            Button {
                drone.toggleArm()
            } label: {
                Text(drone.armRequested ? "DISARM" : "ARM")
                    .font(.caption.bold().monospaced())
                    .frame(minWidth: 74)
                    .padding(.vertical, 7)
                    .background(drone.armRequested ? Color.orange : Color.green.opacity(0.85))
                    .foregroundColor(.black)
                    .cornerRadius(8)
            }

            // EMERGENCY STOP Button
            Button {
                drone.triggerEmergencyStop()
            } label: {
                Text("STOP")
                    .font(.caption.bold().monospaced())
                    .frame(minWidth: 64)
                    .padding(.vertical, 7)
                    .background(Color.red)
                    .foregroundColor(.white)
                    .cornerRadius(8)
            }
        }
    }

    private var statusBanner: some View {
        HStack {
            Text(drone.isConnected ? drone.telemetry.statusMessage : "Kết nối Wi-Fi 'DroneTapBay' (IP 192.168.4.1 · UDP :4210)")
                .font(.caption2.monospaced())
                .foregroundColor(drone.telemetry.stateCode == 3 ? .red : .white.opacity(0.85))
                .lineLimit(1)
            Spacer()
            if drone.emergencyStop {
                Button("Xóa E-STOP") {
                    drone.clearEmergencyStop()
                }
                .font(.caption2.bold())
                .padding(.horizontal, 8)
                .padding(.vertical, 3)
                .background(Color.red.opacity(0.35))
                .foregroundColor(.white)
                .cornerRadius(5)
            }
            Text(String(format: "Loop %uµs", drone.telemetry.loopUs))
                .font(.caption2.monospaced())
                .foregroundColor(.gray)
        }
        .padding(.horizontal, 10)
        .padding(.vertical, 4)
        .background(Color.white.opacity(0.05))
        .cornerRadius(6)
    }

    // MARK: - Center Attitude & 4 Motor Bars

    private var centerTelemetryPanel: some View {
        VStack(spacing: 10) {
            // Compact Artificial Horizon
            ZStack {
                RoundedRectangle(cornerRadius: 12)
                    .fill(Color.black.opacity(0.5))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.white.opacity(0.15), lineWidth: 1))

                VStack(spacing: 4) {
                    HStack(spacing: 14) {
                        angleCell("ROLL", drone.telemetry.roll, .cyan)
                        angleCell("PITCH", drone.telemetry.pitch, .orange)
                        angleCell("YAW", drone.telemetry.yaw, .purple)
                    }
                    Divider().background(Color.white.opacity(0.12))
                    // 4 Motor PWM Bars (X-Frame order)
                    VStack(spacing: 4) {
                        HStack(spacing: 8) {
                            motorBar("M1 FL", drone.telemetry.m1)
                            motorBar("M2 FR", drone.telemetry.m2)
                        }
                        HStack(spacing: 8) {
                            motorBar("M3 RL", drone.telemetry.m3)
                            motorBar("M4 RR", drone.telemetry.m4)
                        }
                    }
                }
                .padding(10)
            }
            .frame(maxWidth: 260, maxHeight: 148)

            // Quick Cut Throttle to 0% button
            Button {
                leftY = 0.0
                drone.updateLeftStick(throttleUs: 1000.0, yawRate: 0.0)
            } label: {
                Text("HẠ GA VỀ 0%")
                    .font(.caption2.bold().monospaced())
                    .padding(.horizontal, 14)
                    .padding(.vertical, 6)
                    .background(Color.white.opacity(0.1))
                    .foregroundColor(.cyan)
                    .cornerRadius(6)
            }
        }
    }

    private func angleCell(_ label: String, _ val: Float, _ color: Color) -> some View {
        VStack(spacing: 1) {
            Text(label)
                .font(.system(size: 9, weight: .bold, design: .monospaced))
                .foregroundColor(.gray)
            Text(String(format: "%+.1f°", val))
                .font(.system(size: 13, weight: .bold, design: .monospaced))
                .foregroundColor(color)
        }
    }

    private func motorBar(_ label: String, _ pwm: UInt16) -> some View {
        let pct = min(max(Double(Int(pwm) - 1000) / 1000.0, 0.0), 1.0)
        return VStack(alignment: .leading, spacing: 2) {
            HStack {
                Text(label)
                    .font(.system(size: 9, weight: .bold, design: .monospaced))
                    .foregroundColor(.gray)
                Spacer()
                Text("\(pwm)")
                    .font(.system(size: 9, weight: .bold, design: .monospaced))
                    .foregroundColor(.white)
            }
            GeometryReader { geo in
                ZStack(alignment: .leading) {
                    Capsule().fill(Color.white.opacity(0.12))
                    Capsule()
                        .fill(pct > 0.75 ? Color.red : (pct > 0.4 ? Color.orange : Color.green))
                        .frame(width: geo.size.width * pct)
                }
            }
            .frame(height: 6)
        }
    }

    private var stateColor: Color {
        switch drone.telemetry.stateCode {
        case 2: return .green
        case 3: return .red
        default: return .yellow
        }
    }
}
