import CryptoKit
import Foundation

/// A verified, unpacked release: the two kexts Radeonized installs.
struct ReleaseBundle: Hashable {
    let tag: String
    let folder: URL
    let efiKext: URL          // RembrandtGPU.kext -> EFI/OC/Kexts
    let framebufferKext: URL  // RBAMDFramebuffer.kext -> /Library/Extensions
    let zip: URL              // what root unpacks again for itself
    let sha256: String        // the checksum it must still match
}

/// A release built into this copy of the app (`make-app.sh --bundle-release`). The build
/// writes `offline/manifest.json` beside the zip and its `.sha256`; nothing else describes it.
struct EmbeddedRelease: Decodable, Hashable {
    let tag: String
    let zip: String
    let sha256: String
}

/// What the app's own bundle says about a built-in release. `damaged` is not `absent`:
/// an app that carries a release it cannot read still carries one, so it stays offline-first.
enum EmbeddedState: Equatable {
    case absent
    case present(EmbeddedRelease)
    case damaged(String)
}

/// Downloads the latest GitHub release of Radeonized, checks its SHA-256, and unpacks it.
/// Only the GitHub API and the release assets are contacted, and only by `fetchLatest`,
/// which runs when the user asks for it. `offlineBundle` never touches the network.
enum ReleaseFetcher {
    static let repo = "FranciumOS-org/Radeonized"

    /// The release built into this app, if any. Reads one small file and no network.
    static func embeddedState() -> EmbeddedState {
        guard let folder = embeddedFolder else { return .absent }
        let manifest = folder.appendingPathComponent("manifest.json")
        guard FileManager.default.fileExists(atPath: manifest.path) else { return .absent }
        do {
            let release = try JSONDecoder().decode(EmbeddedRelease.self, from: Data(contentsOf: manifest))
            return .present(release)
        } catch {
            return .damaged("its manifest.json cannot be read (\(error.localizedDescription))")
        }
    }

    /// Verifies and unpacks the release built into this app. Offline-first: this creates no
    /// URLSession and makes no request. The embedded zip is copied into the cache, and the
    /// COPY is hashed and must match both the embedded .sha256 and the manifest before it is
    /// unpacked, exactly as the online path unpacks a download.
    static func offlineBundle(report: @escaping @Sendable (ProgressEvent) -> Void) throws -> ReleaseBundle {
        let built: EmbeddedRelease
        switch embeddedState() {
        case .present(let found):
            built = found
        case .absent:
            throw RadeonizeError.message("This copy of Radeonize has no release built into it. Use the online check instead.")
        case .damaged(let why):
            throw RadeonizeError.message("The release built into this app cannot be used: \(why). Nothing was installed. Use the online check, or rebuild the app.")
        }

        let total = 3
        report(.step(1, total, "Using the release built into this app (\(built.tag))"))

        // The manifest is data read from the bundle. Its tag names a folder and its zip
        // name is a file, so neither may carry a separator or a relative part.
        let sha = built.sha256.lowercased()
        guard built.tag.range(of: #"^v[0-9][0-9A-Za-z._-]*$"#, options: .regularExpression) != nil,
              built.zip.hasSuffix(".zip"), !built.zip.contains("/"), built.zip != "..",
              sha.range(of: #"^[0-9a-f]{64}$"#, options: .regularExpression) != nil,
              let folder = embeddedFolder else {
            throw RadeonizeError.message("The release manifest built into this app is malformed. Nothing was installed.")
        }
        let source = folder.appendingPathComponent(built.zip)
        let sidecar = folder.appendingPathComponent(built.zip + ".sha256")
        guard FileManager.default.fileExists(atPath: source.path),
              let sidecarText = try? String(contentsOf: sidecar, encoding: .utf8) else {
            throw RadeonizeError.message("The release built into this app is incomplete: \(built.zip) or its .sha256 is missing. Nothing was installed.")
        }
        let sidecarSum = sidecarText.split(whereSeparator: { $0.isWhitespace }).first.map { String($0).lowercased() } ?? ""

        report(.step(2, total, "Checking the SHA-256 against the built-in .sha256 and manifest"))
        let cache = try cacheFolder(for: built.tag)
        let zipPath = cache.appendingPathComponent("release.zip")
        try? FileManager.default.removeItem(at: zipPath)
        try FileManager.default.copyItem(at: source, to: zipPath)
        let actual = try sha256Hex(of: zipPath)
        guard actual == sha, actual == sidecarSum else {
            try? FileManager.default.removeItem(at: zipPath)
            throw RadeonizeError.message("The release built into this app does not match its own checksums (zip \(actual), manifest \(sha), .sha256 \(sidecarSum)). Nothing was installed.")
        }

        report(.step(3, total, "Unpacking the two kexts"))
        return try unpack(zipPath, folder: cache, tag: built.tag, sha256: sha)
    }

    /// Hidden launch argument `--selftest-offline`: runs `offlineBundle` with no window, prints
    /// what it found, and exits. Run it with the network blocked to show the path needs none.
    static func selfTestOffline() -> Never {
        do {
            let bundle = try offlineBundle { event in
                switch event {
                case let .step(number, total, label): print("step \(number)/\(total) \(label)")
                case let .sub(_, text): print("  \(text)")
                }
            }
            print("tag \(bundle.tag)")
            print("efi \(bundle.efiKext.path)")
            print("framebuffer \(bundle.framebufferKext.path)")
            exit(0)
        } catch {
            print("FAILED \(error.localizedDescription)")
            exit(1)
        }
    }

    private static var embeddedFolder: URL? {
        Bundle.main.resourceURL?.appendingPathComponent("offline", isDirectory: true)
    }

    private static func sha256Hex(of url: URL) throws -> String {
        let data = try Data(contentsOf: url, options: .mappedIfSafe)
        return SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
    }

    /// `report` gets the four steps and the download's byte progress as they happen.
    static func fetchLatest(report: @escaping @Sendable (ProgressEvent) -> Void) async throws -> ReleaseBundle {
        let total = 4
        report(.step(1, total, "Asking GitHub for the latest release"))

        let api = URL(string: "https://api.github.com/repos/\(repo)/releases/latest")!
        var request = URLRequest(url: api)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("Radeonize", forHTTPHeaderField: "User-Agent")
        let (data, response) = try await URLSession.shared.data(for: request)
        let code = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard code == 200 else {
            throw RadeonizeError.message("No published release yet (GitHub answered \(code)). The project needs a release with a .zip and a .sha256 file first.")
        }

        struct Release: Decodable {
            struct Asset: Decodable {
                let name: String
                let browser_download_url: URL
            }
            let tag_name: String
            let assets: [Asset]
        }
        let release = try JSONDecoder().decode(Release.self, from: data)
        // The checksum has to be THIS zip's. Taking the first .sha256 in the
        // list would pick another asset's sidecar - a release that also ships
        // the app's own .dmg.sha256 would then fail with a checksum mismatch
        // that looks like a corrupted download. So: prefer "<zip name>.sha256"
        // and fall back to a lone .sha256 only when there is exactly one.
        let shaCandidates = release.assets.filter { $0.name.hasSuffix(".sha256") }
        guard let zipAsset = release.assets.first(where: { $0.name.hasSuffix(".zip") }),
              let shaAsset = shaCandidates.first(where: { $0.name == zipAsset.name + ".sha256" })
                  ?? (shaCandidates.count == 1 ? shaCandidates.first : nil) else {
            throw RadeonizeError.message(
                "Release \(release.tag_name) has no .zip with a matching .sha256. "
                + "Expected \(release.assets.first(where: { $0.name.hasSuffix(".zip") })?.name ?? "<name>.zip")"
                + ".sha256 beside it.")
        }

        let (shaData, _) = try await URLSession.shared.data(from: shaAsset.browser_download_url)
        let expected = String(decoding: shaData, as: UTF8.self)
            .split(whereSeparator: { $0.isWhitespace }).first.map { String($0).lowercased() }
        guard let expected, expected.count == 64 else {
            throw RadeonizeError.message("The .sha256 file is not a SHA-256 checksum.")
        }

        report(.step(2, total, "Downloading \(zipAsset.name)"))
        let downloaded = try await Downloader.file(from: zipAsset.browser_download_url) { fraction, text in
            report(.sub(fraction, text))
        }

        report(.step(3, total, "Checking the SHA-256 against the release"))
        let zipData = try Data(contentsOf: downloaded, options: .mappedIfSafe)
        let actual = SHA256.hash(data: zipData).map { String(format: "%02x", $0) }.joined()
        guard actual == expected else {
            throw RadeonizeError.message("Checksum mismatch: the download does not match the release's .sha256. Nothing was installed.")
        }

        report(.step(4, total, "Unpacking the two kexts"))
        let folder = try cacheFolder(for: release.tag_name)
        let zipPath = folder.appendingPathComponent("release.zip")
        try? FileManager.default.removeItem(at: zipPath)
        try FileManager.default.moveItem(at: downloaded, to: zipPath)
        return try unpack(zipPath, folder: folder, tag: release.tag_name, sha256: expected)
    }

    /// Unpacks a release zip into `folder/unpacked` and finds the two kexts. Shared by the
    /// online and the built-in path, so both unpack the same way.
    private static func unpack(_ zipPath: URL, folder: URL, tag: String, sha256: String) throws -> ReleaseBundle {
        let unpacked = folder.appendingPathComponent("unpacked", isDirectory: true)
        try? FileManager.default.removeItem(at: unpacked)
        let unzip = Shell.run("/usr/bin/ditto", ["-x", "-k", zipPath.path, unpacked.path])
        guard unzip.status == 0 else {
            throw RadeonizeError.message("Could not unpack the release: \(unzip.stderr)")
        }

        guard let efi = findBundle(named: "RembrandtGPU.kext", in: unpacked),
              let fb = findBundle(named: "RBAMDFramebuffer.kext", in: unpacked) else {
            throw RadeonizeError.message("The release does not contain both RembrandtGPU.kext and RBAMDFramebuffer.kext.")
        }
        return ReleaseBundle(tag: tag, folder: unpacked, efiKext: efi, framebufferKext: fb,
                             zip: zipPath, sha256: sha256)
    }

    private static func cacheFolder(for tag: String) throws -> URL {
        // The tag names a folder, and the online path takes it from GitHub.
        guard tag.range(of: "^v[0-9]+(\\.[0-9]+)*([-.][0-9A-Za-z]+)*$", options: .regularExpression) != nil else {
            throw RadeonizeError.message("The release tag \(tag) is not a version number.")
        }
        let base = AppPaths.support.appendingPathComponent("releases/\(tag)", isDirectory: true)
        try FileManager.default.createDirectory(at: base, withIntermediateDirectories: true)
        return base
    }

    private static func findBundle(named name: String, in root: URL) -> URL? {
        guard let walker = FileManager.default.enumerator(at: root, includingPropertiesForKeys: nil) else { return nil }
        for case let url as URL in walker where url.lastPathComponent == name {
            return url
        }
        return nil
    }
}

/// Downloads one file and reports how far along it is, as bytes arrive.
private final class Downloader: NSObject, URLSessionDownloadDelegate {
    private let onProgress: @Sendable (Double?, String) -> Void
    private var continuation: CheckedContinuation<URL, Error>?
    private var session: URLSession?

    private init(onProgress: @escaping @Sendable (Double?, String) -> Void) {
        self.onProgress = onProgress
    }

    static func file(from url: URL, onProgress: @escaping @Sendable (Double?, String) -> Void) async throws -> URL {
        let downloader = Downloader(onProgress: onProgress)
        return try await withCheckedThrowingContinuation { continuation in
            downloader.continuation = continuation
            let session = URLSession(configuration: .default, delegate: downloader, delegateQueue: nil)
            downloader.session = session
            session.downloadTask(with: url).resume()
        }
    }

    func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask,
                    didWriteData bytesWritten: Int64, totalBytesWritten: Int64,
                    totalBytesExpectedToWrite: Int64) {
        let done = ByteCountFormatter.string(fromByteCount: totalBytesWritten, countStyle: .file)
        if totalBytesExpectedToWrite > 0 {
            let all = ByteCountFormatter.string(fromByteCount: totalBytesExpectedToWrite, countStyle: .file)
            let fraction = min(1, Double(totalBytesWritten) / Double(totalBytesExpectedToWrite))
            onProgress(fraction, "\(done) of \(all)")
        } else {
            onProgress(nil, "\(done) so far")
        }
    }

    func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask,
                    didFinishDownloadingTo location: URL) {
        let code = (downloadTask.response as? HTTPURLResponse)?.statusCode ?? 0
        guard code == 200 else {
            finish(.failure(RadeonizeError.message("The download answered \(code).")))
            return
        }
        // The system deletes `location` when this method returns, so move it first.
        let kept = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString + ".zip")
        do {
            try FileManager.default.moveItem(at: location, to: kept)
            finish(.success(kept))
        } catch {
            finish(.failure(error))
        }
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        if let error { finish(.failure(error)) }
    }

    private func finish(_ result: Result<URL, Error>) {
        guard let continuation else { return }
        self.continuation = nil
        session?.finishTasksAndInvalidate()
        session = nil
        switch result {
        case .success(let url): continuation.resume(returning: url)
        case .failure(let error): continuation.resume(throwing: error)
        }
    }
}

enum AppPaths {
    /// ~/Library/Application Support/Radeonize
    static var support: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dir = base.appendingPathComponent("Radeonize", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }
}
