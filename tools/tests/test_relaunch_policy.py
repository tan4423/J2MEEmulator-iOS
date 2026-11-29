"""Immediate relaunch is allowed only after real owner retirement."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[2]
class RelaunchPolicyTest(unittest.TestCase):
    def test_no_artificial_cooldown(self):
        library=(ROOT/"J2MEEmulator/UI/AppsListViewController.swift").read_text()
        game=(ROOT/"J2MEEmulator/UI/GameViewController.swift").read_text()
        for name in ("relaunchDeadlines","relaunchInterval","relaunchRemaining","relaunchDenial","recordRetiredGame"):
            self.assertNotIn(name,library+game)
        launch=library.split("private func launchGameTab(",1)[1]
        self.assertIn("holdsNativeInstance(for: app.path, cloneID: cloneID)",launch)
        self.assertIn("memoryLaunchDenial()",launch)
        self.assertIn("jvm_bridge_supported_concurrent_sessions()",launch)
        self.assertIn("jvm_bridge_3d_conflict_for_jar",launch)
        self.assertIn("jvm_bridge_session_is_active_for_token(launchingToken)",game)
if __name__=="__main__":unittest.main()
