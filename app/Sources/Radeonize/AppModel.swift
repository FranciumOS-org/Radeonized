import AppKit
import Foundation
import SwiftUI

/// Everything the window shows. Blocking work runs detached; results land on the main actor.
@MainActor
final class AppModel: ObservableObject {
    @Published var compatibility = Compatibility()
    @Published var volumes: [EFIVolume] = []
    @Published var selectedVolume: String?
    @Published var release: ReleaseBundle?
    /// The release built into this copy of the app, if any. Read once at launch; no network.
    @Published private(set) var embeddedState: EmbeddedState
    @Published var backups: [BackupItem] = []
    @Published var status = ""
    @Published var busy = false

    @Published var reportText = ""
    @Published var reportSent: String?

    /// Live view of the operation that is running (or the last one that ran).
    let progress = OperationProgress()

    init() {
        embeddedState = ReleaseFetcher.embeddedState()
    }

    var selected: EFIVolume? { volumes.first { $0.id == selectedVolume } }
    var owner: String { NSUserName() }

    // MARK: Scan

    func refresh() async {
        busy = true
        defer { busy = false }
        async let compat = Task.detached { CompatibilityCheck.run() }.value
        async let efi = Task.detached { EFIScanner.scan() }.value
        compatibility = await compat
        volumes = await efi
        if selected == nil { selectedVolume = volumes.first(where: { $0.hasOpenCore })?.id ?? volumes.first?.id }
        backups = BackupStore.list()
    }

    /// Launch. When a release is built into the app, verifies and unpacks it; that operation
    /// ends with a refresh of this Mac. Otherwise reads this Mac. Offline-first: the network
    /// is not touched here.
    func start() async {
        if release == nil, case .present = embeddedState {
            await useEmbeddedRelease()
        } else {
            await refresh()
        }
    }

    // MARK: Release

    /// The release built into this app: verify its zip against the embedded .sha256 and the
    /// manifest, then unpack it. Reports the same steps the online path reports.
    func useEmbeddedRelease() async {
        guard case .present(let built) = embeddedState else { return }
        let progress = self.progress
        await perform("Using the release built into this app (\(built.tag))", slug: "offline-verify") {
            let bundle = try await Task.detached(priority: .userInitiated) {
                try ReleaseFetcher.offlineBundle { event in
                    Task { @MainActor in progress.apply(event) }
                }
            }.value
            self.release = bundle
            return "Verified \(bundle.tag) from this app's own copy: SHA-256 matched. Nothing was downloaded. Unpacked to \(bundle.folder.path)"
        }
    }

    /// The online path. Runs only when the user asks for it.
    func fetchRelease() async {
        let progress = self.progress
        await perform("Downloading the latest Radeonized", slug: "download") {
            let bundle = try await ReleaseFetcher.fetchLatest { event in
                Task { @MainActor in progress.apply(event) }
            }
            self.release = bundle
            return "Verified \(bundle.tag): SHA-256 matched. Unpacked to \(bundle.folder.path)"
        }
    }

    // MARK: Install

    func installEFI() async {
        guard let release, let volume = selected else { return }
        let backup = BackupStore.newFolder(.efi)
        await perform("Radeonizing the EFI on \(volume.id)", slug: "efi-install") {
            let out = try await Privileged.run([
                "efi-install", volume.id, release.zip.path, release.sha256,
                backup.lastPathComponent, self.owner,
            ], progress: self.progress)
            return out + "\nReboot, then check the plugin with Diagnostics."
        }
    }

    func installFramebuffer() async {
        guard let release else { return }
        let backup = BackupStore.newFolder(.framebuffer)
        await perform("Radeonizing the framebuffer", slug: "fb-install") {
            // The UUID is read here, from the binary we are about to install, and
            // the helper checks it inside the collection after the write.
            let binary = release.framebufferKext.appendingPathComponent("Contents/MacOS/RBAMDFramebuffer")
            let uuid = try MachOUUID.read(from: binary)
            return try await Privileged.run([
                "fb-install", release.zip.path, release.sha256, backup.lastPathComponent, self.owner, uuid,
            ], progress: self.progress)
        }
    }

    // MARK: Restore

    func restore(_ item: BackupItem) async {
        switch item.kind {
        case .efi:
            guard let device = selected?.id ?? item.efiDevice else {
                status = "No EFI partition selected."
                return
            }
            await perform("Restoring the EFI from \(item.date)", slug: "efi-restore") {
                try await Privileged.run(["efi-restore", device, item.url.lastPathComponent, self.owner], progress: self.progress)
            }
        case .framebuffer:
            await perform("Restoring the framebuffer from \(item.date)", slug: "fb-restore") {
                try await Privileged.run(["fb-restore", item.url.lastPathComponent, self.owner], progress: self.progress)
            }
        }
    }

    // MARK: Report

    func buildReport() async {
        busy = true
        defer { busy = false }
        reportText = await DiagnosticsReport.build()
        reportSent = nil
    }

    func sendReport() async {
        let text = reportText
        busy = true
        defer { busy = false }
        do {
            let id = try await DiagnosticsReport.send(text)
            reportSent = id
            status = "Report sent. Reference: \(id)"
        } catch {
            status = error.localizedDescription
        }
    }

    // MARK: Helpers

    private func perform(_ title: String, slug: String, _ work: () async throws -> String) async {
        busy = true
        defer { busy = false }
        progress.begin(title: title, slug: slug)
        status = title + "…"
        do {
            let message = try await work()
            status = message
            progress.finish(success: true, message: message)
        } catch {
            let text = error.localizedDescription
            status = "Failed: \(text)"
            progress.finish(success: false, message: text)
        }
        await refresh()
    }
}
