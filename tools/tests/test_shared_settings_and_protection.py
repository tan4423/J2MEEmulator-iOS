"""Contracts for retired protection screen and on-demand status."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2] / "J2MEEmulator"

class SharedSettingsAndProtectionTest(unittest.TestCase):
    def test_retired_protection_and_preserved_proxy(self):
        source = (ROOT / "UI/AppsListViewController.swift").read_text()
        scene = (ROOT / "SceneDelegate.swift").read_text()
        for retired in ("JarBoxProtectionPreferences", "jarBoxSleepCover", "armAutoProtection", "cancelAutoProtection", "libraryInputChanged"):
            self.assertNotIn(retired, source)
            self.assertNotIn(retired, scene)
        self.assertNotIn("JarBoxActivityWindow", scene)
        self.assertIn('UIAction(title: "Ẩn ứng dụng"', source)
        self.assertIn("JarBoxProxySettingsController(style: .insetGrouped)", source)
        self.assertIn("JarBoxProxyProfiles.save(updated)", source)

    def test_default_background_audio_and_bounded_status(self):
        source = (ROOT / "UI/AppsListViewController.swift").read_text()
        scene = (ROOT / "SceneDelegate.swift").read_text()
        delegate = (ROOT / "AppDelegate.swift").read_text()
        self.assertIn("j2me_audio_background_start()", scene.split("func sceneWillResignActive", 1)[1].split("func sceneWillEnterForeground", 1)[0])
        self.assertIn("j2me_audio_background_stop()", scene.split("func sceneDidBecomeActive", 1)[1].split("func sceneWillResignActive", 1)[0])
        self.assertIn("samplingDuration: TimeInterval = 15", source)
        self.assertIn("self.stopSampling()", source)
        self.assertIn("Timer(timeInterval: 1, repeats: true)", source)
        self.assertNotIn("Timer(", delegate)
        self.assertNotIn("treo_process_cpu_seconds", delegate)
        self.assertIn("UNNotificationAction", delegate)

if __name__ == "__main__":
    unittest.main()
