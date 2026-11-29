import SwiftUI

// =============================================================================
// PidTuningView.swift — Bảng hiệu chỉnh PID trực tuyến qua UDP Binary
// =============================================================================

struct PidTuningView: View {
    @EnvironmentObject var drone: UdpDroneClient
    @Environment(\.dismiss) private var dismiss

    @State private var draft = PidParams()
    @State private var syncRollPitch = true

    var body: some View {
        NavigationStack {
            Form {
                if drone.telemetry.armed {
                    Section {
                        Text("⚠ Drone đang ARMED. Hãy DISARM trước khi lưu hoặc reset PID!")
                            .foregroundColor(.red)
                            .font(.footnote.bold())
                    }
                }

                Section {
                    Toggle("Đồng bộ Roll ↔ Pitch (Khung chữ X đối xứng)", isOn: $syncRollPitch)
                }

                Section("Vòng ngoài — Angle Loop") {
                    pidSlider("Angle Kp (Roll)", value: $draft.angleKpRoll, range: 0.5...8.0, step: 0.1)
                    if !syncRollPitch {
                        pidSlider("Angle Kp (Pitch)", value: $draft.angleKpPitch, range: 0.5...8.0, step: 0.1)
                    }
                }

                Section("Vòng trong — Rate Loop (Roll\(syncRollPitch ? " & Pitch" : ""))") {
                    pidSlider("Rate Kp", value: $draft.rateKpRoll, range: 0.05...2.5, step: 0.05)
                    pidSlider("Rate Ki", value: $draft.rateKiRoll, range: 0.0...1.0, step: 0.02)
                    pidSlider("Rate Kd", value: $draft.rateKdRoll, range: 0.0...0.06, step: 0.002, decimals: 4)
                }

                if !syncRollPitch {
                    Section("Vòng trong — Rate Loop (Pitch)") {
                        pidSlider("Rate Kp (Pitch)", value: $draft.rateKpPitch, range: 0.05...2.5, step: 0.05)
                        pidSlider("Rate Ki (Pitch)", value: $draft.rateKiPitch, range: 0.0...1.0, step: 0.02)
                        pidSlider("Rate Kd (Pitch)", value: $draft.rateKdPitch, range: 0.0...0.06, step: 0.002, decimals: 4)
                    }
                }

                Section("Trục xoay — Yaw Rate") {
                    pidSlider("Yaw Kp", value: $draft.rateKpYaw, range: 0.1...4.0, step: 0.1)
                    pidSlider("Yaw Ki", value: $draft.rateKiYaw, range: 0.0...1.0, step: 0.02)
                }

                Section {
                    HStack {
                        Button("Đọc từ ESP32") {
                            drone.requestPid()
                        }
                        Spacer()
                        Button("Khôi phục mặc định", role: .destructive) {
                            drone.resetPid()
                        }
                        .disabled(drone.telemetry.armed)
                    }
                }
            }
            .navigationTitle("Hiệu chỉnh PID (UDP)")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Đóng") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Lưu Flash") {
                        var toSave = draft
                        if syncRollPitch {
                            toSave.angleKpPitch = toSave.angleKpRoll
                            toSave.rateKpPitch  = toSave.rateKpRoll
                            toSave.rateKiPitch  = toSave.rateKiRoll
                            toSave.rateKdPitch  = toSave.rateKdRoll
                        }
                        drone.savePid(toSave)
                        dismiss()
                    }
                    .disabled(drone.telemetry.armed)
                }
            }
            .onAppear {
                draft = drone.pidParams
                drone.requestPid()
            }
            .onChange(of: drone.pidParams) { updated in
                draft = updated
            }
        }
    }

    private func pidSlider(
        _ title: String,
        value: Binding<Float>,
        range: ClosedRange<Float>,
        step: Float,
        decimals: Int = 2
    ) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text(title).font(.subheadline)
                Spacer()
                Text(String(format: "%.\(decimals)f", value.wrappedValue))
                    .font(.subheadline.bold().monospaced())
                    .foregroundColor(.cyan)
            }
            Slider(
                value: Binding(
                    get: { Double(value.wrappedValue) },
                    set: { value.wrappedValue = Float($0) }
                ),
                in: Double(range.lowerBound)...Double(range.upperBound),
                step: Double(step)
            )
        }
    }
}
