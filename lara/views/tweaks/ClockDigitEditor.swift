import SwiftUI
import UIKit
import ImageIO
import UniformTypeIdentifiers

struct ClockDigitLink: View {
    var body: some View {
        Section {
            NavigationLink {
                ClockDigitEditor()
            } label: {
                Label("Customize clock digits", systemImage: "photo.stack")
            }
        } footer: {
            Text("Use your own still images and GIFs for 0–9. Return to Anime Clock to apply.")
        }
        .laraCardRow()
    }
}

private struct ClockDigitEditor: View {
    @AppStorage("animeClockAnimated") private var animate = true
    @State private var digit = 0
    @State private var importing = false
    @State private var pickingPack = false
    @State private var busy = false
    @State private var confirmReset = false
    @State private var message = ""
    @State private var problem = ""
    @State private var revision = 0
    @State private var thumbs = [Int: UIImage]()
    @State private var custom = Set<Int>()
    @State private var gifs = Set<Int>()

    private var bodyLabel: String {
        if !custom.contains(digit) { return "Built-in" }
        return gifs.contains(digit) ? (animate ? "Animated GIF" : "GIF • first frame") : "Still image"
    }

    var body: some View {
        List {
            Section {
                HStack(spacing: 18) {
                    ClockDigitMotion(url: LDACustomURL(digit) ?? LDADefaultURL(digit, animate),
                                     animated: animate)
                        .id("\(revision)-\(digit)-\(animate)")
                        .frame(width: 72, height: 160)
                        .accessibilityHidden(true)
                    VStack(alignment: .leading, spacing: 6) {
                        Text("Digit \(digit)").font(.title2.bold())
                        Text(bodyLabel).foregroundStyle(.secondary)
                        Text("\(custom.count) of 10 customized").font(.footnote)
                        if busy { ProgressView("Saving…") }
                    }
                }
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 5), spacing: 10) {
                    ForEach(0..<10, id: \.self) { i in
                        Button {
                            digit = i
                            message = ""
                        } label: {
                            VStack(spacing: 3) {
                                Group {
                                    if let img = thumbs[i] {
                                        Image(uiImage: img).resizable().scaledToFit()
                                    } else {
                                        Image(systemName: "photo")
                                    }
                                }.frame(height: 64)
                                Text(String(i)).font(.headline.monospacedDigit())
                                Text(custom.contains(i) ? (gifs.contains(i) ? "GIF" : "Still") : "Default")
                                    .font(.caption2).lineLimit(1).minimumScaleFactor(0.65)
                            }
                            .padding(.vertical, 7).frame(maxWidth: .infinity)
                            .background(Color.accentColor.opacity(i == digit ? 0.18 : 0.04),
                                        in: RoundedRectangle(cornerRadius: 11))
                            .overlay(RoundedRectangle(cornerRadius: 11)
                                .stroke(i == digit ? Color.accentColor : Color.clear, lineWidth: 2))
                        }
                        .buttonStyle(.plain)
                        .accessibilityLabel("Digit \(i)")
                        .accessibilityAddTraits(i == digit ? .isSelected : [])
                    }
                }
                Button {
                    pickingPack = false
                    importing = true
                } label: { Label("Choose image for \(digit)", systemImage: "photo") }
                Button("Reset digit \(digit)", role: .destructive) {
                    save(url: nil, target: digit)
                }.disabled(!custom.contains(digit))
            } footer: {
                Text("One image per number, shared across hours, minutes and seconds. Turn on Animated characters to play GIFs. Stills stay still.")
            }
            Section {
                Button {
                    pickingPack = true
                    importing = true
                } label: { Label("Import all 10 from ZIP", systemImage: "doc.zipper") }
                Button("Reset all digits", role: .destructive) { confirmReset = true }
                    .disabled(custom.isEmpty)
            } footer: {
                Text("Place exactly one image for each digit in the ZIP, such as 0.png, 1.gif and 2.jpg through 9. One enclosing folder is fine.")
            }
            if !message.isEmpty { Text(message).font(.footnote) }
        }
        .navigationTitle("Clock digits")
        .navigationBarTitleDisplayMode(.inline)
        .disabled(busy)
        .navigationBarBackButtonHidden(busy)
        .onAppear { reload() }
        .fileImporter(isPresented: $importing,
                      allowedContentTypes: pickingPack ? [.zip] : [.png, .jpeg, .gif, .heic, .heif],
                      allowsMultipleSelection: false) { result in
            switch result {
            case .success(let files):
                if let url = files.first { save(url: url, target: pickingPack ? -1 : digit) }
            case .failure(let error):
                if (error as NSError).code != NSUserCancelledError { problem = error.localizedDescription }
            }
        }
        .alert("Couldn't save clock artwork", isPresented: Binding(
            get: { !problem.isEmpty }, set: { if !$0 { problem = "" } }
        )) { Button("OK", role: .cancel) {} } message: { Text(problem) }
        .confirmationDialog("Restore all ten built-in digits?", isPresented: $confirmReset,
                            titleVisibility: .visible) {
            Button("Reset all digits", role: .destructive) { save(url: nil, target: -1) }
        }
    }

    private func reload() {
        var images = [Int: UIImage]()
        var overrides = Set<Int>()
        var animations = Set<Int>()
        for i in 0..<10 {
            let selected = LDACustomURL(i)
            if let selected {
                overrides.insert(i)
                if selected.pathExtension.lowercased() == "gif" { animations.insert(i) }
            }
            if let url = selected ?? LDADefaultURL(i, animate),
               let src = CGImageSourceCreateWithURL(url as CFURL, nil),
               let cg = CGImageSourceCreateImageAtIndex(src, 0, nil) {
                images[i] = UIImage(cgImage: cg)
            }
        }
        thumbs = images
        custom = overrides
        gifs = animations
        revision += 1
    }

    private func save(url: URL?, target: Int) {
        guard !busy else { return }
        busy = true
        message = ""
        Task { @MainActor in
            let error: String? = await Task.detached(priority: .userInitiated) { () -> String? in
                if let url { return LDAImportFile(url, target) }
                return LDAReset(target)
            }.value
            busy = false
            if let error { problem = error; return }
            reload()
            message = "Saved. Return to Anime Clock and tap Apply changes, or turn the clock on."
        }
    }
}

// Only animate the selected thumbnail. The grid always uses lightweight stills.
private struct ClockDigitMotion: UIViewRepresentable {
    let url: URL?
    let animated: Bool
    func makeUIView(context: Context) -> UIImageView {
        let view = UIImageView()
        view.contentMode = .scaleAspectFit
        view.clipsToBounds = true
        guard let url, let src = CGImageSourceCreateWithURL(url as CFURL, nil),
              let first = CGImageSourceCreateImageAtIndex(src, 0, nil) else { return view }
        view.image = UIImage(cgImage: first)
        let count = CGImageSourceGetCount(src)
        guard animated, count > 1, count <= 128 else { return view }
        var frames = [UIImage]()
        var delays = [Double]()
        for i in 0..<count {
            guard let cg = CGImageSourceCreateImageAtIndex(src, i, nil) else { return view }
            let properties = CGImageSourceCopyPropertiesAtIndex(src, i, nil) as? [String: Any]
            let info = properties?[kCGImagePropertyGIFDictionary as String] as? [String: Any]
            let d = (info?[kCGImagePropertyGIFDelayTime as String] as? NSNumber)?.doubleValue ?? 0.1
            delays.append(d >= 0.02 ? min(d, 10) : 0.1)
            frames.append(UIImage(cgImage: cg))
        }
        let duration = delays.reduce(0, +)
        let step = max(0.02, duration / 400)
        var sequence = [UIImage]()
        for (i, frame) in frames.enumerated() {
            sequence += Array(repeating: frame, count: max(1, Int((delays[i] / step).rounded())))
        }
        view.animationImages = sequence
        view.animationDuration = duration
        view.startAnimating()
        return view
    }
    func updateUIView(_ view: UIImageView, context: Context) {}
    static func dismantleUIView(_ view: UIImageView, coordinator: ()) {
        view.stopAnimating()
        view.animationImages = nil
    }
}
