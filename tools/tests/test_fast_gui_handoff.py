"""Fast GUI handoff: host execution of exact shared state and source contracts.
UIKit timing and actual device behaviour require a separate iPhone test.
"""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]/"J2MEEmulator/UI"
GAME=(ROOT/"GameViewController.swift").read_text()
LIB=(ROOT/"AppsListViewController.swift").read_text()
def method(s,sig):
    i=s.index(sig)
    return s[i:s.index("\n    }",i)+6]
class FastGUI(unittest.TestCase):
    def test_shared_state_real_swift(self):
        swift=shutil.which("swiftc")
        if not swift:self.skipTest("Swift unavailable")
        a=LIB.index("    private var gameTabScrollOffsets:")
        b=LIB.index("    private var pendingTabMutation:",a)
        code="import Foundation\nclass GameViewController { enum PadMode { case directions, numbers, hidden } }\nclass Library {\n"+LIB[a:b]+"\n}\n"
        code+=r'''
let lib=Library()
let a="Nick.jar", b="Avatar.jar"
precondition(lib.sharedTabScrollOffset(for:a)==nil)
precondition(lib.sharedPadMode(for:a)==.directions)
for i in 0..<10000 {
    lib.rememberTabScrollOffset(CGFloat(i),for:a)
    lib.rememberPadMode(.numbers,for:a)
    precondition(lib.sharedTabScrollOffset(for:a)==CGFloat(i))
    precondition(lib.sharedPadMode(for:a)==.numbers)
    precondition(lib.sharedTabScrollOffset(for:b)==nil)
    precondition(lib.sharedPadMode(for:b)==.directions)
    lib.rememberPadMode(.hidden,for:a)
    precondition(lib.sharedPadMode(for:a)==.hidden)
}
lib.rememberTabScrollOffset(-30,for:a)
precondition(lib.sharedTabScrollOffset(for:a)==0)
lib.rememberTabScrollOffset(.infinity,for:a)
precondition(lib.sharedTabScrollOffset(for:a)==0)
lib.rememberTabScrollOffset(77,for:b)
precondition(lib.sharedTabScrollOffset(for:a)==0)
precondition(lib.sharedTabScrollOffset(for:b)==77)
'''
        # Whitespace around binary operators is required by Swift.
        code=code.replace("==.", " == .")
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"gui.swift";p.write_text(code)
            e=Path(d)/"gui"
            subprocess.run([swift,"-swift-version","5",str(p),"-o",str(e)],check=True,timeout=60)
            subprocess.run([str(e)],check=True,timeout=10)
    def test_minimal_tab_reveal_real_swift(self):
        swift=shutil.which("swiftc")
        if not swift:self.skipTest("Swift unavailable")
        fn=method(GAME,"    private static func tabRevealOffset(").replace("private static func","func",1)
        code="import Foundation\n"+fn+"\n"
        code+=r'''
func check(_ x:CGFloat,_ width:CGFloat,_ total:CGFloat,_ l:CGFloat,_ r:CGFloat,_ expected:CGFloat) {
    precondition(tabRevealOffset(current:x,viewport:width,content:total,left:l,right:r)==expected)
}
check(0,300,512,468,512,212) // last tab aligns right
check(0,300,512,52,96,0) // new neighbor of tab 1 remains visible
check(100,300,512,380,424,124) // clipped right
check(100,300,512,52,96,52) // clipped left
check(124,300,512,380,424,124) // idempotent
check(212,300,200,52,96,0) // clamp after shrink
check(-50,300,512,52,96,0) // bounce left
check(500,300,512,468,512,212) // bounce right
check(0,0,512,468,512,0) // unlaid viewport
for n in 1...50 {
    let total=CGFloat(n*52-8)
    for i in 0..<n {
        let l=CGFloat(i*52), r=l+44
        let x=tabRevealOffset(current:100,viewport:300,content:total,left:l,right:r)
        precondition(x>=0 && x<=max(0,total-300))
        precondition(l>=x && r<=x+300)
    }
}
'''
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"reveal.swift";p.write_text(code)
            e=Path(d)/"reveal"
            subprocess.run([swift,"-swift-version","5",str(p),"-o",str(e)],check=True,timeout=60)
            subprocess.run([str(e)],check=True,timeout=10)
        appear=method(GAME,"    override func viewDidAppear(")
        self.assertLess(appear.index("restoreTabScrollOffset(x)"),appear.index("revealSelectedTabAfterHandoff()"))
        reveal=method(GAME,"    private func revealSelectedTabAfterHandoff(")
        self.assertIn("firstIndex(where: { $0.id == cloneID })",reveal)
        self.assertLess(reveal.index("restoreTabScrollOffset(target)"),reveal.index("rememberTabScrollOffset()"))
        refresh=method(GAME,"    private func refreshGameTabStrip()")
        self.assertNotIn("revealSelectedTabAfterHandoff()",refresh)
    def test_model_changes_only_rebuild_ordered_identities(self):
        s=method(GAME,"    private func refreshGameTabStrip()")
        self.assertIn("guard renderedTabItems != items else { return }",s)
        self.assertIn("let rebuild = renderedTabItems?.map { $0.id } != items.map { $0.id }",s)
        self.assertLess(s.index("if rebuild {"),s.index("gameTabStack.removeArrangedSubview"))
        self.assertIn("let position = String(index + 1)",s)
        self.assertIn("self?.switchGameTab(to: tab.id)",s)
        self.assertIn("tabStripDots[index].isHidden = !tab.running",s)
        self.assertIn("button.accessibilityLabel = tab.title",s)
    def test_scroll_and_keyboard_handoff(self):
        park=method(GAME,"    @objc private func openLibraryKeepingGame()")
        self.assertLess(park.index("guard parkedTreoActive else"),park.index("rememberTabScrollOffset()"))
        self.assertLess(park.index("rememberTabScrollOffset()"),park.index("libraryIsPresented = true"))
        appear=method(GAME,"    override func viewDidAppear(")
        self.assertIn("library.sharedPadMode(for: jarPath)",appear)
        self.assertIn("restoreTabScrollOffset(x)",appear)
        mode=method(GAME,"    private func setPadMode(")
        self.assertIn("guard ownsVisibleGameSession()",mode)
        self.assertIn("rememberPadMode(mode, for: jarPath)",mode)
    def test_no_hidden_layout_or_early_native_focus(self):
        cover=method(LIB,"    func beginGameTabTransition(")
        self.assertNotIn("layoutIfNeeded",cover)
        self.assertIn("cover.autoresizingMask",cover)
        park=method(LIB,"    func managedGameDidPark(")
        self.assertLess(park.index("guard gameTabTransitionCover == nil"),park.index("reloadData"))
        focus=method(GAME,"    private func restoreManagedGameFocus()")
        self.assertLess(focus.index("bindGameFrameView("),focus.index("jvm_bridge_focus_session("))
        self.assertIn("if eligible { unbindGameFrameView(",focus)
        self.assertIn("visible == 0 || visible == gameSessionToken",focus)
if __name__=="__main__":unittest.main()
