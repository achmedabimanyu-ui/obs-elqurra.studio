// Menekan tombol di jendela OBS lewat fitur aksesibilitas macOS.
// klik daftar | klik tekan <awal nama tombol>
import AppKit
import ApplicationServices

let args = CommandLine.arguments
guard let app = NSWorkspace.shared.runningApplications.first(where: { $0.executableURL?.lastPathComponent == "OBS" }) else {
	print("OBS tidak berjalan"); exit(2)
}
guard AXIsProcessTrusted() else { print("tidak ada izin aksesibilitas"); exit(3) }

func get(_ e: AXUIElement, _ name: String) -> CFTypeRef? {
	var v: CFTypeRef?
	return AXUIElementCopyAttributeValue(e, name as CFString, &v) == .success ? v : nil
}
func label(_ e: AXUIElement) -> String {
	for a in ["AXTitle", "AXDescription", "AXValue"] {
		if let s = get(e, a) as? String, !s.isEmpty { return s }
	}
	return ""
}
var all: [(role: String, name: String, element: AXUIElement)] = []
func walk(_ e: AXUIElement, _ depth: Int) {
	let role = get(e, "AXRole") as? String ?? "?"
	if role == "AXMenuBar" { return }
	all.append((role, label(e), e))
	if depth < 40, let kids = get(e, "AXChildren") as? [AXUIElement] {
		for k in kids { walk(k, depth + 1) }
	}
}
walk(AXUIElementCreateApplication(app.processIdentifier), 0)

if args.count > 2, args[1] == "tekan" {
	let hits = all.filter { ["AXButton", "AXCheckBox", "AXRadioButton"].contains($0.role) && $0.name.hasPrefix(args[2]) }
	guard let hit = hits.first else { print("tombol '\(args[2])' tidak ada"); exit(1) }
	let result = AXUIElementPerformAction(hit.element, "AXPress" as CFString)
	print("tekan '\(hit.name)' -> \(result.rawValue)")
} else {
	for a in all where !a.name.isEmpty { print(a.role, a.name) }
}
