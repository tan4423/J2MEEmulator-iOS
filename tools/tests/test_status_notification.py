"""JarBox status notifications stay quiet and use one replaceable system entry."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "J2MEEmulator/AppDelegate.swift"


class StatusNotificationDeliveryTest(unittest.TestCase):
    def test_background_status_is_single_passive_silent_entry(self):
        source = APP.read_text(encoding="utf-8")
        publish = source.split("static func publish(library:", 1)[1].split(
            "\n    }\n}", 1
        )[0]

        self.assertIn('static let identifier = "jarbox.running.status"', source)
        self.assertIn("guard counts.tabs > 0 else { clear(); return }", publish)
        self.assertIn("content.sound = nil", publish)
        self.assertIn("content.interruptionLevel = .passive", publish)
        self.assertIn("mode=passive", publish)
        self.assertNotIn("content.interruptionLevel = .active", publish)
        self.assertIn(
            "center.removePendingNotificationRequests(withIdentifiers: [identifier])",
            source,
        )
        self.assertIn(
            "center.removeDeliveredNotifications(withIdentifiers: [identifier])",
            source,
        )
        self.assertEqual(publish.count("UNNotificationRequest(identifier: identifier"), 1)
        self.assertNotIn("Timer(", publish)

    def test_status_notification_is_never_presented_as_foreground_banner(self):
        source = APP.read_text(encoding="utf-8")
        start = source.index(
            "nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,\n"
            "        willPresent notification:"
        )
        end = source.index(
            "\n    nonisolated func userNotificationCenter", start + 1
        )
        handler = source[start:end]

        self.assertIn(
            "completionHandler(status ? [] : [.banner, .list])", handler
        )
        self.assertNotIn("completionHandler(status &&", handler)


if __name__ == "__main__":
    unittest.main()
