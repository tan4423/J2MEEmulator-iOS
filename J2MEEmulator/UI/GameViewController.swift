//
//  GameViewController.swift
//  J2MEEmulator
//
//  Runs a single J2ME MIDlet. Presented modally with zoom transition.
//  Layout mode determines the arrangement of screen and controls.
//

import UIKit
import CoreFoundation
import Darwin

// MARK: - Layout mode (extensible for future layouts)

enum GameLayoutMode {
    case portrait
    case ngage      // Landscape: D-pad left, screen center, numpad right
    // Future: .classic   — Portrait: screen top, keyboard bottom
    // Future: .fullscreen — Landscape: screen fills, overlay controls
}

// The logical cells include the visual gaps so sliding never drops a key there.
private enum JarBoxPadGrid {
    static let codes: [Int32] = [49, -1, 51, -3, -5, -4, 55, -2, 57]

    static func cell(_ index: Int, in bounds: CGRect) -> CGRect {
        let w = bounds.width / 3
        let h = bounds.height / 3
        return CGRect(x: bounds.minX + CGFloat(index % 3) * w,
                      y: bounds.minY + CGFloat(index / 3) * h, width: w, height: h)
    }

    static func code(at point: CGPoint, in bounds: CGRect, previous: Int32?) -> Int32? {
        guard bounds.width > 0, bounds.height > 0, bounds.contains(point) else { return nil }
        if let previous, let index = codes.firstIndex(of: previous),
           cell(index, in: bounds).insetBy(dx: -3, dy: -3).contains(point) {
            return previous
        }
        let col = min(2, Int((point.x - bounds.minX) / (bounds.width / 3)))
        let row = min(2, Int((point.y - bounds.minY) / (bounds.height / 3)))
        return codes[row * 3 + col]
    }

    static func effectiveCodes(_ pressed: Set<Int32>) -> Set<Int32> {
        let left = !pressed.isDisjoint(with: [49, -3, 55])
        let right = !pressed.isDisjoint(with: [51, -4, 57])
        let up = !pressed.isDisjoint(with: [49, -1, 51])
        let down = !pressed.isDisjoint(with: [55, -2, 57])
        let x = (right ? 1 : 0) - (left ? 1 : 0)
        let y = (down ? 1 : 0) - (up ? 1 : 0)
        var result: Set<Int32> = []
        if x != 0 || y != 0 { result.insert(codes[(y + 1) * 3 + x + 1]) }
        if pressed.contains(-5) { result.insert(-5) }
        return result
    }
}

// One continuous touch region, with independent finger ownership.
// Softkeys remain independent sibling controls and can be held simultaneously.
private final class JarBoxDirectionalPad: UIView {
    private var keys: [UIButton] = []
    private var trackedTouches: Set<ObjectIdentifier> = []
    private var touchCodes: [ObjectIdentifier: Int32] = [:]
    private var trackedToken: UInt64 = 0
    private var activeCodes: Set<Int32> = []
    var visibleToken: (() -> UInt64?)?
    var onTransition: ((UInt64, Set<Int32>, Set<Int32>) -> Void)?

    override init(frame: CGRect) {
        super.init(frame: frame)
        isMultipleTouchEnabled = true
        let titles = ["↖", "↑", "↗", "←", "", "→", "↙", "↓", "↘"]
        let labels = ["Chéo trái trên", "Lên", "Chéo phải trên", "Trái", "Hành động",
                      "Phải", "Chéo trái dưới", "Xuống", "Chéo phải dưới"]
        for (index, title) in titles.enumerated() {
            let button = UIButton(type: .system)
            button.isUserInteractionEnabled = false
            button.accessibilityLabel = labels[index]
            button.setTitle(title, for: .normal)
            button.titleLabel?.font = .systemFont(ofSize: 19, weight: .semibold)
            button.setTitleColor(.white, for: .normal)
            button.tintColor = .white
            if index == 4 {
                button.setImage(UIImage(systemName: "square.fill"), for: .normal)
                button.setPreferredSymbolConfiguration(
                    UIImage.SymbolConfiguration(pointSize: 15, weight: .medium), forImageIn: .normal)
            }
            button.backgroundColor = UIColor(white: 0.17, alpha: 1)
            button.layer.cornerRadius = 7
            keys.append(button)
            addSubview(button)
        }
    }

    required init?(coder: NSCoder) { fatalError() }

    override func layoutSubviews() {
        super.layoutSubviews()
        for (index, button) in keys.enumerated() {
            button.frame = JarBoxPadGrid.cell(index, in: bounds).insetBy(dx: 2, dy: 2)
        }
    }

    private func refreshPressedCodes() {
        let pressed = Set(touchCodes.values)
        let next = JarBoxPadGrid.effectiveCodes(pressed)
        for (index, button) in keys.enumerated() {
            let code = JarBoxPadGrid.codes[index]
            let highlighted = pressed.contains(code) || next.contains(code)
            button.backgroundColor = UIColor(white: highlighted ? 0.32 : 0.17, alpha: 1)
        }
        guard next != activeCodes else { return }
        let previous = activeCodes
        activeCodes = next
        onTransition?(trackedToken, previous, next)
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let token = visibleToken?(), token != 0 else { return }
        if !trackedTouches.isEmpty && trackedToken != token { cancelGameInput() }
        trackedToken = token
        for touch in touches {
            let id = ObjectIdentifier(touch)
            trackedTouches.insert(id)
            update(touch, id: id)
        }
        refreshPressedCodes()
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard visibleToken?() == trackedToken else { cancelGameInput(); return }
        for touch in touches {
            let id = ObjectIdentifier(touch)
            guard trackedTouches.contains(id) else { continue }
            update(touch, id: id)
        }
        refreshPressedCodes()
    }

    private func update(_ touch: UITouch, id: ObjectIdentifier) {
        touchCodes[id] = JarBoxPadGrid.code(at: touch.location(in: self), in: bounds,
                                           previous: touchCodes[id])
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        for touch in touches {
            let id = ObjectIdentifier(touch)
            trackedTouches.remove(id)
            touchCodes.removeValue(forKey: id)
        }
        refreshPressedCodes()
        if trackedTouches.isEmpty { trackedToken = 0 }
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        touchesEnded(touches, with: event)
    }

    func cancelGameInput() {
        trackedTouches.removeAll()
        touchCodes.removeAll()
        refreshPressedCodes()
        trackedToken = 0
    }
}

// MARK: - GameViewController

class GameViewController: UIViewController {

    let jarPath: String
    // nil is the original installation; non-nil is an independent tab
    // using the same immutable JAR bytes but its own RMS and settings.
    let cloneID: UUID?
    let appName: String
    let appIcon: UIImage
    let canvasWidth: Int
    let canvasHeight: Int
    let render3dScale: Int
    let fpsLimit: Int
    let layoutMode: GameLayoutMode

    private let emulatorView = EmulatorView()
    private lazy var formView = FormView()
    private lazy var listView = J2MEListView()
    private let backButton = UIButton(type: .system)
    private let closeTabButton = UIButton(type: .system)
    private var endedTabDismissalInFlight = false
    private let lskButton = UIButton(type: .system)
    private let rskButton = UIButton(type: .system)
    private let softKeyHaptic = UIImpactFeedbackGenerator(style: .light)

    // Controls — created based on layoutMode
    private var joystickView: JoystickView?
    private var numpadView: NumpadView?
    enum PadMode { case directions, numbers, hidden }
    private var padMode: PadMode = .directions
    private var directionalPad: JarBoxDirectionalPad?
    private var portraitPanel: UIView?
    private var portraitControlsHeight: NSLayoutConstraint?
    private var portraitPanelCollapsedHeight: NSLayoutConstraint?
    private var portraitCanvasAspect: NSLayoutConstraint?
    private var portraitDirectionBottom: NSLayoutConstraint?
    private var portraitNumberBottom: NSLayoutConstraint?
    private let screenMenu = UIButton(type: .system)
    private let gameTabScroll = UIScrollView()
    private let gameTabStack = UIStackView()
    private struct TabStripItem: Equatable {
        let id: UUID?
        let title: String
        let running: Bool
        let role: String?
    }
    private var renderedTabItems: [TabStripItem]?
    private var tabStripButtons: [UIButton] = []
    private var tabStripDots: [UIView] = []
    private var tabRoleBadges: [UIImageView] = []
    private let tabAddButton = UIButton(type: .system)
    private let tabRemoveButton = UIButton(type: .system)
    private let tabActions = UIStackView()
    private var gameTabHeight: NSLayoutConstraint?
    private var requestedTabSwitch: (() -> Void)?
    private var heldDirections: Set<Int32> = []
    private var heldSoftKeys: Set<Int32> = []
    private var directionTimers: [Int32: Timer] = [:]

    init(jarPath: String, appName: String, appIcon: UIImage,
         canvasWidth: Int = 240, canvasHeight: Int = 320,
         render3dScale: Int = 3, fpsLimit: Int = 0,
         layoutMode: GameLayoutMode = .portrait,
         cloneID: UUID? = nil) {
        self.jarPath = jarPath
        self.cloneID = cloneID
        self.appName = appName
        self.appIcon = appIcon
        self.canvasWidth = canvasWidth
        self.canvasHeight = canvasHeight
        self.render3dScale = render3dScale
        self.fpsLimit = fpsLimit
        self.layoutMode = layoutMode
        super.init(nibName: nil, bundle: nil)
    }

    required init?(coder: NSCoder) { fatalError() }

    deinit {
        // The render target is weak. An older controller must not clear the
        // render target that a newer game session has already registered.
        alertTimeoutWork?.cancel()
        startupWatchdog?.cancel()
        stopEscalationWork?.cancel()
        stopRescueWork?.cancel()
        // An old controller may die while a newer session owns the VM.
        if activeGameViewController === self &&
            ownsJVMSession && gameSessionToken != 0 &&
            jvm_bridge_session_token() == gameSessionToken &&
            jvm_bridge_session_is_active() != 0 {
            // Only this controller's still-live JVM may modify process-wide
            // Treo/GC state. In particular, token 0 must never authorize an
            // old controller after a newly started game inherited the UI.
            if parkedTreoActive {
                // deinit may not be actor-isolated under strict Swift checks.
                // Keep this last-resort native reset direct, without
                // invoking an actor-isolated instance method from deinit.
                _ = treo_park_end_for_token(gameSessionToken)
            }
        }
    }

    private var alertTimeoutWork: DispatchWorkItem?
    private var didStartGame = false
    private var startupWatchdog: DispatchWorkItem?
    private var startupBeganAt: TimeInterval?
    private var startupFirstSurface = "pending"
    var startupRequestedAt: TimeInterval?
    private var startupRequestToSurface = "pending"
    private var startupAdmissionMs = "pending"
    private var stopEscalationWork: DispatchWorkItem?
    private var stopRescueWork: DispatchWorkItem?
    private var ownsJVMSession = false
    private var gameSessionToken: UInt64 = 0
    private var gameStopRequested = false
    private var stopRecoveryAvailable = false
    private weak var stopRecoveryAlert: UIAlertController?
    // One *live* miniJVM remains owned by this controller while the library
    // overlays it. This is a parked foreground session, not a second JVM.
    private var libraryIsPresented = false
    // The root library holds a strong reference to this controller while
    // its JVM lives. The reverse link must remain weak.
    weak var sessionLibrary: AppsListViewController?
    // Automatic Treo belongs to the parked JVM, not a black-screen UI.
    // Explicitly undone on resume, Stop and JVM termination.
    private var parkedTreoActive = false
    // Event-based measurements only: no library timer or CPU poller.
    private var parkedStartedAt: TimeInterval?
    private var parkedCPUStart: Double?
    // Raw per-session baselines for on-demand game details. Never poll in the library.
    // A game may request an MIDP Alert while the library covers the game.
    // Present it only after returning to the game, not atop the library.
    private var deferredGameAlert = false
    private var startupTimeoutShown = false
    private var gameIdleTimerPreviouslyDisabled: Bool?

    override var prefersStatusBarHidden: Bool { true }

    override var supportedInterfaceOrientations: UIInterfaceOrientationMask {
        switch layoutMode {
        case .portrait: return .portrait
        case .ngage: return .landscape
        }
    }

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black
        if let library = sessionLibrary { padMode = library.sharedPadMode(for: jarPath) }

        emulatorView.canvasWidth = canvasWidth
        emulatorView.canvasHeight = canvasHeight

        switch layoutMode {
        case .portrait: setupNGageLayout(portrait: true)
        case .ngage: setupNGageLayout()
        }
        // Present the game canvas directly; no intermediate icon or fade.
        view.bringSubviewToFront(backButton)
        view.bringSubviewToFront(closeTabButton)
        emulatorView.onFirstFrame = { [weak self] in
            self?.finishStartupWatchdog(readySurface: "canvas")
        }

        // Register native callbacks only after acquiring the exclusive
        // miniJVM slot in startGame. Early registration could make a stale
        // controller steal an active game's render target.
    }

    override func viewDidAppear(_ animated: Bool) {
        super.viewDidAppear(animated)
        // Keep the screen awake only while the game is visible. Locking the
        // phone while NSO auto/Treo is active may suspend Java execution.
        // The library itself must NOT permanently disable auto-lock.
        if gameIdleTimerPreviouslyDisabled == nil {
            gameIdleTimerPreviouslyDisabled = UIApplication.shared.isIdleTimerDisabled
        }
        UIApplication.shared.isIdleTimerDisabled = true
        if let library = sessionLibrary {
            let shared = library.sharedPadMode(for: jarPath)
            if padMode != shared {
                padMode = shared
                applyPadMode()
            }
        }
        if sessionLibrary != nil, libraryIsPresented {
            restoreManagedGameFocus()
        } else {
            startGame()
        }
        refreshGameTabStrip()
        if let x = sessionLibrary?.sharedTabScrollOffset(for: jarPath) {
            restoreTabScrollOffset(x)
        }
        revealSelectedTabAfterHandoff()
    }

    override func viewDidDisappear(_ animated: Bool) {
        super.viewDidDisappear(animated)
        formView.cancelAutomaticTextFocus()
        if let previous = gameIdleTimerPreviouslyDisabled {
            UIApplication.shared.isIdleTimerDisabled = previous
            gameIdleTimerPreviouslyDisabled = nil
        }
        if !ownsJVMSession && (isBeingDismissed || presentingViewController == nil) {
            sessionLibrary?.managedGameDidEnd(self)
        }
    }

    override func didReceiveMemoryWarning() {
        super.didReceiveMemoryWarning()
        restoreSafeGCForMemoryPressure()
    }

    // Both automatic parked Treo and manual Smart GC use native session
    // state. The visitor is a no-op for a retired or non-running token,
    // and the native fallback is idempotent when Smart GC is disabled.
    func restoreSafeGCForMemoryPressure() {
        guard holdsNativeGameSession() else { return }
        _ = treo_gc_smart_force_safe_for_token(gameSessionToken)
        // A parked, non-visible controller need not retain the last UIKit
        // snapshot. Native Canvas backing stays alive and resume redraws.
        if libraryIsPresented, parkedTreoActive,
           jvm_bridge_session_is_parked(gameSessionToken) == 1 {
            emulatorView.clearPendingGameFrame()
            emulatorView.layer.contents = nil
        }
    }

    // ============================================================
    // MARK: - N-Gage layout
    // ============================================================
    //
    //  ┌──────────────────────────────────────────────────────┐
    //  │ [X]                                                   │
    //  │  ┌─────────┐  ┌──────────────┐  ┌───────────────┐  │
    //  │  │         │  │              │  │ [LSK]   [RSK] │  │
    //  │  │  ╭───╮  │  │  J2ME Canvas │  │ [1] [2] [3]  │  │
    //  │  │  │ ○ │  │  │   240×320    │  │ [4] [5] [6]  │  │
    //  │  │  ╰───╯  │  │              │  │ [7] [8] [9]  │  │
    //  │  │joystick │  │              │  │ [*] [0] [#]  │  │
    //  │  └─────────┘  └──────────────┘  └───────────────┘  │
    //  └──────────────────────────────────────────────────────┘

    private func setupGameTabStrip() {
        gameTabScroll.translatesAutoresizingMaskIntoConstraints = false
        gameTabScroll.showsHorizontalScrollIndicator = false
        gameTabScroll.isDirectionalLockEnabled = true
        gameTabScroll.clipsToBounds = true
        gameTabScroll.backgroundColor = .black
        gameTabScroll.isHidden = true
        view.addSubview(gameTabScroll)
        tabActions.axis = .horizontal
        tabActions.spacing = 8
        tabActions.translatesAutoresizingMaskIntoConstraints = false
        tabActions.isHidden = true
        view.addSubview(tabActions)
        for (button, symbol, label) in [
            (tabRemoveButton, "minus", "Xóa tab cuối"),
            (tabAddButton, "plus", "Thêm tab")
        ] {
            button.setImage(UIImage(systemName: symbol), for: .normal)
            button.tintColor = .white
            button.backgroundColor = UIColor(white: 0.15, alpha: 1)
            button.layer.cornerRadius = 7
            button.accessibilityLabel = label
            button.setPreferredSymbolConfiguration(
                UIImage.SymbolConfiguration(pointSize: 16, weight: .medium), forImageIn: .normal)
            button.widthAnchor.constraint(equalToConstant: 40).isActive = true
            tabActions.addArrangedSubview(button)
        }
        tabAddButton.addTarget(self, action: #selector(addTabAtEndTapped), for: .touchUpInside)
        tabRemoveButton.addTarget(self, action: #selector(removeLastTabTapped), for: .touchUpInside)
        gameTabStack.axis = .horizontal
        gameTabStack.alignment = .fill
        gameTabStack.spacing = 8
        gameTabStack.distribution = .fill
        gameTabStack.translatesAutoresizingMaskIntoConstraints = false
        gameTabScroll.addSubview(gameTabStack)
        let height = gameTabScroll.heightAnchor.constraint(equalToConstant: 10)
        gameTabHeight = height
        NSLayoutConstraint.activate([
            height,
            // Keep the fixed controls outside the scrolling strip. A real
            // gutter and safe-area margins remain even on narrow phones.
            gameTabScroll.topAnchor.constraint(equalTo: backButton.bottomAnchor, constant: 3),
            gameTabScroll.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor, constant: 12),
            gameTabScroll.trailingAnchor.constraint(equalTo: tabActions.leadingAnchor, constant: -8),
            tabActions.trailingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.trailingAnchor, constant: -12),
            tabActions.topAnchor.constraint(equalTo: gameTabScroll.topAnchor, constant: 5),
            tabActions.heightAnchor.constraint(equalToConstant: 40),
            gameTabStack.leadingAnchor.constraint(equalTo: gameTabScroll.contentLayoutGuide.leadingAnchor),
            // Preserve the final badge pixel at the end of the clipped scroll strip.
            gameTabStack.trailingAnchor.constraint(equalTo: gameTabScroll.contentLayoutGuide.trailingAnchor, constant: -1),
            gameTabStack.topAnchor.constraint(equalTo: gameTabScroll.contentLayoutGuide.topAnchor, constant: 5),
            gameTabStack.bottomAnchor.constraint(equalTo: gameTabScroll.contentLayoutGuide.bottomAnchor, constant: -5),
            gameTabStack.heightAnchor.constraint(equalTo: gameTabScroll.frameLayoutGuide.heightAnchor, constant: -10)
        ])
    }

    // Event-based only. No tab timer, canvas copy, or new native owner.
    private func refreshGameTabStrip() {
        guard layoutMode == .portrait, let library = sessionLibrary else { return }
        let tabs = library.gameTabItems(for: self)
        gameTabHeight?.constant = 50
        gameTabScroll.isHidden = false
        tabActions.isHidden = false
        let ready = ownsLiveGameSession() && startupWatchdog == nil && !gameStopRequested && !library.tabMutationInProgress
        tabAddButton.isEnabled = tabs.count < JarBoxGameStorage.maxTotalTabs && ready
        tabRemoveButton.isEnabled = tabs.count > 1 && ready
        tabAddButton.alpha = tabAddButton.isEnabled ? 1 : 0.35
        tabRemoveButton.alpha = tabRemoveButton.isEnabled ? 1 : 0.35
        // A JAR's ordered identities are stable across ordinary focus and
        // readiness changes. Rebuild only when that ordered set changes.
        let items = tabs.map { TabStripItem(id: $0.id, title: $0.title, running: $0.running,
            role: JarBoxGameStorage.tabRole(jarPath: jarPath, cloneID: $0.id)) }
        guard renderedTabItems != items else { return }
        let rebuild = renderedTabItems?.map { $0.id } != items.map { $0.id }
        let previousOffset = renderedTabItems == nil ? library.sharedTabScrollOffset(for: jarPath) : gameTabScroll.contentOffset.x
        renderedTabItems = items
        if rebuild {
            for child in gameTabStack.arrangedSubviews {
                gameTabStack.removeArrangedSubview(child)
                child.removeFromSuperview()
            }
            tabStripButtons.removeAll(keepingCapacity: true)
            tabStripDots.removeAll(keepingCapacity: true)
            tabRoleBadges.removeAll(keepingCapacity: true)
            for tab in tabs {
                let selected = tab.id == cloneID
                let button = UIButton(type: .system)
                button.setTitleColor(.white, for: .normal)
                button.titleLabel?.font = .monospacedDigitSystemFont(ofSize: 13, weight: selected ? .semibold : .regular)
                button.contentEdgeInsets = UIEdgeInsets(top: 4, left: 4, bottom: 0, right: 4)
                button.setContentCompressionResistancePriority(.defaultHigh, for: .horizontal)
                let dot = UIView()
                dot.backgroundColor = .systemGreen
                dot.layer.cornerRadius = 3
                dot.isUserInteractionEnabled = false
                dot.translatesAutoresizingMaskIntoConstraints = false
                button.addSubview(dot)
                NSLayoutConstraint.activate([
                    dot.centerXAnchor.constraint(equalTo: button.centerXAnchor),
                    dot.centerYAnchor.constraint(equalTo: button.topAnchor),
                    dot.widthAnchor.constraint(equalToConstant: 6),
                    dot.heightAnchor.constraint(equalToConstant: 6),
                    button.widthAnchor.constraint(equalToConstant: 44)
                ])
                let badge = UIImageView()
                badge.contentMode = .center
                badge.tintColor = .white
                badge.backgroundColor = UIColor(white: 0.25, alpha: 1)
                badge.layer.cornerRadius = 4
                badge.isUserInteractionEnabled = false
                badge.translatesAutoresizingMaskIntoConstraints = false
                button.addSubview(badge)
                NSLayoutConstraint.activate([
                    badge.widthAnchor.constraint(equalToConstant: 14),
                    badge.heightAnchor.constraint(equalToConstant: 14),
                    badge.topAnchor.constraint(equalTo: button.topAnchor, constant: -4),
                    badge.trailingAnchor.constraint(equalTo: button.trailingAnchor, constant: 1)
                ])
                tabRoleBadges.append(badge)
                button.backgroundColor = UIColor(white: selected ? 0.30 : 0.13, alpha: 1)
                button.layer.cornerRadius = 7
                button.accessibilityTraits = selected ? [.button, .selected] : .button
                // The displayed index may change; actions capture stable UUID.
                button.addAction(UIAction { [weak self] _ in
                    self?.switchGameTab(to: tab.id)
                }, for: .touchUpInside)
                gameTabStack.addArrangedSubview(button)
                tabStripButtons.append(button)
                tabStripDots.append(dot)
            }
        }
        var selectedButton: UIButton?
        for (index, tab) in tabs.enumerated() {
            let button = tabStripButtons[index]
            let selected = tab.id == cloneID
            let position = String(index + 1)
            if button.title(for: .normal) != position { button.setTitle(position, for: .normal) }
            button.accessibilityLabel = tab.title
            tabStripDots[index].isHidden = !tab.running
            let role = items[index].role
            tabRoleBadges[index].image = role.flatMap { Self.roleIcon($0) }
            tabRoleBadges[index].isHidden = role == nil
            button.menu = tab.running ? roleMenu(for: tab.id) : nil
            button.showsMenuAsPrimaryAction = false
            let state = selected ? "Đang chọn" : (tab.running ? "Đang chạy ẩn" : "Chưa mở")
            button.accessibilityValue = state + (role.map { " · " + Self.roleTitle($0) } ?? "")
            if selected { selectedButton = button }
        }
        if rebuild {
            view.layoutIfNeeded()
            if let previousOffset {
                restoreTabScrollOffset(previousOffset)
            } else if let selectedButton {
                gameTabScroll.scrollRectToVisible(gameTabScroll.convert(selectedButton.bounds, from: selectedButton),
                                                  animated: false)
            }
        }
    }

    private static func roleTitle(_ role: String) -> String {
        switch role { case "main": return "Đánh chính"; case "buff": return "Buff"; case "assist": return "Đánh phụ"; default: return "Không có" }
    }

    // Small, cached monochrome silhouettes, no per-frame drawing.
    private static let roleImages: [String: UIImage] = {
        let renderer = UIGraphicsImageRenderer(size: CGSize(width: 11, height: 11))
        let sword = renderer.image { _ in
            UIColor.white.setFill()
            let blade = UIBezierPath()
            blade.move(to: CGPoint(x: 8.7, y: 0.6))
            blade.addLine(to: CGPoint(x: 10.4, y: 0.6))
            blade.addLine(to: CGPoint(x: 10.4, y: 2.3))
            blade.addLine(to: CGPoint(x: 4.8, y: 7.9))
            blade.addLine(to: CGPoint(x: 3.1, y: 6.2))
            blade.close(); blade.fill()
            let guardPath = UIBezierPath()
            guardPath.move(to: CGPoint(x: 1.9, y: 5.2))
            guardPath.addLine(to: CGPoint(x: 5.8, y: 9.1))
            guardPath.addLine(to: CGPoint(x: 6.9, y: 8.0))
            guardPath.addLine(to: CGPoint(x: 3.0, y: 4.1))
            guardPath.close(); guardPath.fill()
            let grip = UIBezierPath()
            grip.move(to: CGPoint(x: 3.0, y: 7.0))
            grip.addLine(to: CGPoint(x: 4.0, y: 8.0))
            grip.addLine(to: CGPoint(x: 1.4, y: 10.6))
            grip.addLine(to: CGPoint(x: 0.4, y: 9.6))
            grip.close(); grip.fill()
        }.withRenderingMode(.alwaysTemplate)
        let cross = renderer.image { _ in
            UIColor.white.setFill()
            UIBezierPath(roundedRect: CGRect(x: 4, y: 0.8, width: 3, height: 9.4), cornerRadius: 0.5).fill()
            UIBezierPath(roundedRect: CGRect(x: 0.8, y: 4, width: 9.4, height: 3), cornerRadius: 0.5).fill()
        }.withRenderingMode(.alwaysTemplate)
        let bolt = renderer.image { _ in
            UIColor.white.setFill()
            let p = UIBezierPath()
            p.move(to: CGPoint(x: 6.5, y: 0.4)); p.addLine(to: CGPoint(x: 1.4, y: 6.1))
            p.addLine(to: CGPoint(x: 5.0, y: 6.1)); p.addLine(to: CGPoint(x: 3.8, y: 10.6))
            p.addLine(to: CGPoint(x: 9.6, y: 4.4)); p.addLine(to: CGPoint(x: 6.0, y: 4.4))
            p.close(); p.fill()
        }.withRenderingMode(.alwaysTemplate)
        return ["main": sword, "buff": cross, "assist": bolt]
    }()

    private static func roleIcon(_ role: String) -> UIImage? { roleImages[role] }

    private func roleMenu(for target: UUID?) -> UIMenu {
        UIMenu(children: [UIDeferredMenuElement.uncached { [weak self] completion in
            guard let self, let library = self.sessionLibrary, !library.tabMutationInProgress,
                  library.gameTabItems(for: self).contains(where: { $0.id == target && $0.running }) else {
                completion([]); return
            }
            let current = JarBoxGameStorage.tabRole(jarPath: self.jarPath, cloneID: target)
            let roles: [String?] = [nil, "main", "buff", "assist"]
            let actions = roles.map { role in
                UIAction(title: role.map { Self.roleTitle($0) } ?? "Không có",
                         image: role.flatMap { Self.roleIcon($0) }, state: role == current ? .on : .off) { [weak self, weak library] _ in
                    guard let self, let library else { return }
                    library.setRole(role, for: self, target: target)
                }
            }
            completion([UIMenu(title: "Biểu tượng", options: .displayInline, children: actions)])
        }])
    }

    private func restoreTabScrollOffset(_ x: CGFloat) {
        guard layoutMode == .portrait, x.isFinite else { return }
        let limit = max(0, gameTabScroll.contentSize.width - gameTabScroll.bounds.width)
        let target = min(max(0, x), limit)
        if abs(gameTabScroll.contentOffset.x - target) > 0.5 {
            gameTabScroll.setContentOffset(CGPoint(x: target, y: gameTabScroll.contentOffset.y), animated: false)
        }
    }

    // Minimal horizontal movement: retain manual scroll if the selected
    // cell is fully visible, otherwise align its nearest clipped edge.
    // Run at handoff, never on periodic state refresh.
    private static func tabRevealOffset(current: CGFloat, viewport: CGFloat,
                                        content: CGFloat, left: CGFloat, right: CGFloat) -> CGFloat {
        guard current.isFinite, viewport.isFinite, content.isFinite,
              left.isFinite, right.isFinite, viewport > 0, content >= 0,
              right >= left else { return current }
        let limit = max(0, content - viewport)
        let base = min(max(0, current), limit)
        let target: CGFloat
        if right - left > viewport || left < base {
            target = left
        } else if right > base + viewport {
            target = right - viewport
        } else {
            target = base
        }
        return min(max(0, target), limit)
    }

    private func revealSelectedTabAfterHandoff() {
        guard layoutMode == .portrait, !libraryIsPresented,
              let items = renderedTabItems,
              let index = items.firstIndex(where: { $0.id == cloneID }),
              tabStripButtons.indices.contains(index) else { return }
        view.layoutIfNeeded()
        let button = tabStripButtons[index]
        let rect = gameTabScroll.convert(button.bounds, from: button)
        let current = gameTabScroll.contentOffset.x
        let target = Self.tabRevealOffset(current: current,
                                         viewport: gameTabScroll.bounds.width,
                                         content: gameTabScroll.contentSize.width,
                                         left: rect.minX, right: rect.maxX)
        restoreTabScrollOffset(target)
        rememberTabScrollOffset()
    }

    private func rememberTabScrollOffset() {
        guard layoutMode == .portrait, isViewLoaded, !libraryIsPresented,
              viewIfLoaded?.window != nil else { return }
        sessionLibrary?.rememberTabScrollOffset(gameTabScroll.contentOffset.x, for: jarPath)
    }

    func gameTabStateDidChange() {
        guard isViewLoaded, view.window != nil, !libraryIsPresented,
              !parkedTreoActive else { return }
        refreshGameTabStrip()
    }

    func showTabOperationError(_ error: Error) {
        guard viewIfLoaded?.window != nil, !isBeingDismissed else { return }
        let alert = UIAlertController(title: "Không thể thực hiện", message: error.localizedDescription,
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "OK", style: .cancel))
        present(alert, animated: true)
    }

    @objc private func addTabAtEndTapped() {
        guard let library = sessionLibrary, ownsVisibleGameSession(), startupWatchdog == nil,
              !gameStopRequested, !libraryIsPresented, presentedViewController == nil else { return }
        do { try library.createTabAtEnd(self); refreshGameTabStrip() }
        catch { showTabOperationError(error) }
    }

    @objc private func removeLastTabTapped() { confirmDeleteTab(rightmost: true) }
    @objc private func removeCurrentTabTapped() { confirmDeleteTab(rightmost: false) }

    private func confirmDeleteTab(rightmost: Bool) {
        guard let library = sessionLibrary, let token = nativeSessionToken,
              ownsVisibleGameSession(), startupWatchdog == nil, !library.tabMutationInProgress,
              !gameStopRequested, !libraryIsPresented, presentedViewController == nil else { return }
        let tabs = library.gameTabItems(for: self)
        guard tabs.count > 1,
              let tab = rightmost ? tabs.last : tabs.first(where: { $0.id == cloneID }),
              let id = tab.id else { return }
        let targetToken = library.tabDeletionToken(for: self, target: id)
        let message = (targetToken == nil ? "" : "Tab này sẽ dừng. ") +
            "Dữ liệu và cài đặt riêng của tab này sẽ bị xóa vĩnh viễn."
        let alert = UIAlertController(title: "Xóa " + tab.title + "?", message: message, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        alert.addAction(UIAlertAction(title: targetToken == nil ? "Xóa" : "Dừng và xóa", style: .destructive) { [weak self, weak library] _ in
            guard let self, let library else { return }
            do { try library.deleteTabFromVisible(self, target: id, expectedSource: token,
                     expectedTarget: targetToken, rightmost: rightmost) }
            catch { self.showTabOperationError(error) }
        })
        present(alert, animated: true)
    }

    func stopForConfirmedDeletion() { requestGameStop(reason: "delete_tab") }

    private func switchGameTab(to target: UUID?) {
        guard target != cloneID, let library = sessionLibrary,
              ownsLiveGameSession(), startupWatchdog == nil,
              !gameStopRequested, !libraryIsPresented,
              presentedViewController == nil else { return }
        do {
            try library.validateGameTabSwitch(self, target: target)
        } catch {
            showTabOperationError(error)
            return
        }
        requestedTabSwitch = { [weak self, weak library] in
            guard let self else { return }
            library?.openGameTabAfterPark(self, cloneID: target)
        }
        defer { requestedTabSwitch = nil }
        openLibraryKeepingGame()
        if !libraryIsPresented, ownsVisibleGameSession(), presentedViewController == nil {
            showTabOperationError(NSError(domain: "JarBox.Tab", code: 1,
                userInfo: [NSLocalizedDescriptionKey: "Chưa thể Treo tab hiện tại. Hãy thử lại."]))
        }
    }

    private func setupNGageLayout(portrait: Bool = false) {
        let joystick = JoystickView()
        let numpad = NumpadView()
        self.joystickView = joystick
        self.numpadView = numpad

        // The game Canvas is the only rendered game image.
        // Do not instantiate the GPU-heavy glow mirror/backdrop blur.
        for v: UIView in [joystick, emulatorView, numpad, lskButton, rskButton, formView, listView, backButton, closeTabButton] {
            v.translatesAutoresizingMaskIntoConstraints = false
            view.addSubview(v)
        }

        formView.isHidden = true
        listView.isHidden = true

        // Soft keys — flanking the game screen at bottom
        for (btn, title) in [(lskButton, "L"), (rskButton, "R")] {
            btn.setTitle(title, for: .normal)
            btn.titleLabel?.font = .systemFont(ofSize: 18, weight: .medium)
            btn.setTitleColor(.white, for: .normal)
            btn.backgroundColor = UIColor(white: 0.12, alpha: 1)
            btn.layer.cornerRadius = 10
            btn.layer.borderColor = UIColor(white: 1, alpha: 0.12).cgColor
            btn.layer.borderWidth = 1
            btn.addTarget(self, action: #selector(softKeyDown(_:)), for: .touchDown)
            btn.addTarget(self, action: #selector(softKeyUp(_:)),
                          for: [.touchUpInside, .touchUpOutside, .touchCancel])
        }
        lskButton.tag = -6
        rskButton.tag = -7

        // Browser-style controls: minimize preserves the session; close stops it.
        for (button, symbol, label) in [
            (backButton, "arrow.down.right.and.arrow.up.left", "Ẩn, giữ game chạy"),
            (closeTabButton, "stop.fill", "Dừng tab")
        ] {
            button.setImage(UIImage(systemName: symbol), for: .normal)
            button.tintColor = button === closeTabButton ? .systemRed : .white
            button.setPreferredSymbolConfiguration(
                UIImage.SymbolConfiguration(pointSize: 16, weight: .medium), forImageIn: .normal)
            button.accessibilityLabel = label
            button.backgroundColor = UIColor(white: 0.15, alpha: 0.85)
            button.layer.cornerRadius = 10
            button.layer.borderColor = UIColor(white: 1, alpha: 0.12).cgColor
            button.layer.borderWidth = 1
        }
        backButton.addTarget(self, action: #selector(backTapped), for: .touchUpInside)
        closeTabButton.addTarget(self, action: #selector(closeTabTapped), for: .touchUpInside)
        NSLayoutConstraint.activate([
            backButton.widthAnchor.constraint(equalToConstant: 44),
            closeTabButton.leadingAnchor.constraint(equalTo: backButton.trailingAnchor, constant: 8),
            closeTabButton.topAnchor.constraint(equalTo: backButton.topAnchor),
            closeTabButton.widthAnchor.constraint(equalToConstant: 44),
            closeTabButton.heightAnchor.constraint(equalToConstant: 40)
        ])

        let canvasRatio: CGFloat = CGFloat(emulatorView.canvasWidth) / CGFloat(emulatorView.canvasHeight)
        let pad: CGFloat = 8

        if portrait {
            let safe = view.safeAreaLayoutGuide
            let panel = UIView()
            portraitPanel = panel
            panel.translatesAutoresizingMaskIntoConstraints = false
            panel.backgroundColor = UIColor(white: 0.07, alpha: 1)
            view.addSubview(panel)
            let dpad = makeDirectionalPad()
            directionalPad = dpad
            for control in [numpad as UIView, dpad as UIView, lskButton, rskButton] {
                panel.addSubview(control)
                control.translatesAutoresizingMaskIntoConstraints = false
            }
            joystick.isHidden = true
            emulatorView.layer.contentsGravity = .resizeAspect
            emulatorView.clipsToBounds = true
            screenMenu.translatesAutoresizingMaskIntoConstraints = false
            screenMenu.setImage(UIImage(systemName: "ellipsis.circle"), for: .normal)
            screenMenu.tintColor = .white
            screenMenu.accessibilityLabel = "Tùy chọn game"
            screenMenu.showsMenuAsPrimaryAction = true
            view.addSubview(screenMenu)
            setupGameTabStrip()
            // Reserve only the controls' minimum height. If the game fits at
            // full width, the remaining space stays below the keypad.
            let height = panel.heightAnchor.constraint(greaterThanOrEqualToConstant: 120)
            portraitControlsHeight = height
            portraitPanelCollapsedHeight = panel.heightAnchor.constraint(equalToConstant: 0)
            let aspect = emulatorView.heightAnchor.constraint(equalTo: emulatorView.widthAnchor,
                                                               multiplier: 1 / canvasRatio)
            aspect.priority = .defaultHigh
            portraitCanvasAspect = aspect
            NSLayoutConstraint.activate([
                backButton.topAnchor.constraint(equalTo: safe.topAnchor, constant: 8),
                backButton.leadingAnchor.constraint(equalTo: safe.leadingAnchor, constant: 12),
                backButton.heightAnchor.constraint(equalToConstant: 40),
                screenMenu.topAnchor.constraint(equalTo: backButton.topAnchor),
                screenMenu.trailingAnchor.constraint(equalTo: safe.trailingAnchor, constant: -12),
                screenMenu.widthAnchor.constraint(equalToConstant: 44),
                screenMenu.heightAnchor.constraint(equalToConstant: 40),
                emulatorView.topAnchor.constraint(equalTo: gameTabScroll.bottomAnchor, constant: 3),
                emulatorView.leadingAnchor.constraint(equalTo: safe.leadingAnchor),
                emulatorView.trailingAnchor.constraint(equalTo: safe.trailingAnchor),
                emulatorView.bottomAnchor.constraint(equalTo: panel.topAnchor),
                panel.leadingAnchor.constraint(equalTo: safe.leadingAnchor),
                panel.trailingAnchor.constraint(equalTo: safe.trailingAnchor),
                panel.bottomAnchor.constraint(equalTo: safe.bottomAnchor),
                emulatorView.heightAnchor.constraint(greaterThanOrEqualToConstant: 0)
            ])
            let left = lskButton
            let right = rskButton
            // The center grid uses two thirds of the safe width; softkeys
            // occupy the side columns, without adding a fourth control row.
            for button in [left, right] {
                button.setTitle(nil, for: .normal)
                button.setImage(UIImage(systemName: "minus"), for: .normal)
                button.tintColor = .white
                button.setPreferredSymbolConfiguration(
                    UIImage.SymbolConfiguration(pointSize: 20, weight: .semibold), forImageIn: .normal)
                button.layer.cornerRadius = 7
            }
            left.accessibilityLabel = "Phím mềm trái"
            right.accessibilityLabel = "Phím mềm phải"
            // First row, aligned with the upper directional keys.
            let softTop = left.topAnchor.constraint(equalTo: panel.topAnchor, constant: 8)
            NSLayoutConstraint.activate([
                left.leadingAnchor.constraint(equalTo: panel.leadingAnchor, constant: 4),
                left.trailingAnchor.constraint(equalTo: dpad.leadingAnchor, constant: -4),
                right.leadingAnchor.constraint(equalTo: dpad.trailingAnchor, constant: 4),
                right.trailingAnchor.constraint(equalTo: panel.trailingAnchor, constant: -4),
                softTop,
                right.topAnchor.constraint(equalTo: left.topAnchor),
                left.heightAnchor.constraint(equalToConstant: 40),
                right.heightAnchor.constraint(equalToConstant: 40)
            ])
            for (padView, minimum, preferred) in [(numpad as UIView, CGFloat(144), CGFloat(160)),
                                                    (dpad as UIView, CGFloat(108), CGFloat(132))] {
                let preferredHeight = padView.heightAnchor.constraint(equalToConstant: preferred)
                // Canvas aspect wins over the optional extra keypad height.
                preferredHeight.priority = UILayoutPriority(740)
                let bottom = padView.bottomAnchor.constraint(lessThanOrEqualTo: panel.bottomAnchor, constant: -6)
                if padView === dpad { portraitDirectionBottom = bottom } else { portraitNumberBottom = bottom }
                NSLayoutConstraint.activate([
                    padView.topAnchor.constraint(equalTo: panel.topAnchor, constant: 6),
                    padView.centerXAnchor.constraint(equalTo: panel.centerXAnchor),
                    padView.widthAnchor.constraint(equalTo: panel.widthAnchor, multiplier: 2.0 / 3.0),
                    padView.heightAnchor.constraint(greaterThanOrEqualToConstant: minimum),
                    preferredHeight
                ])
            }
            for overlay in [formView as UIView, listView as UIView] {
                NSLayoutConstraint.activate([
                    overlay.topAnchor.constraint(equalTo: gameTabScroll.bottomAnchor, constant: 3),
                    overlay.leadingAnchor.constraint(equalTo: view.leadingAnchor),
                    overlay.trailingAnchor.constraint(equalTo: view.trailingAnchor),
                    overlay.bottomAnchor.constraint(equalTo: view.bottomAnchor)
                ])
                view.bringSubviewToFront(overlay)
            }
            applyPadMode()
            return
        }

        // Layout guides for centering controls in the side panels
        let leftArea = UILayoutGuide()
        let rightArea = UILayoutGuide()
        view.addLayoutGuide(leftArea)
        view.addLayoutGuide(rightArea)

        NSLayoutConstraint.activate([
            leftArea.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor),
            leftArea.trailingAnchor.constraint(equalTo: emulatorView.leadingAnchor),

            rightArea.leadingAnchor.constraint(equalTo: emulatorView.trailingAnchor),
            rightArea.trailingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.trailingAnchor),
            // Emulator: centered, aspect ratio, full height with padding
            emulatorView.centerXAnchor.constraint(equalTo: view.centerXAnchor),
            emulatorView.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: pad),
            emulatorView.bottomAnchor.constraint(equalTo: view.bottomAnchor, constant: -pad),
            emulatorView.widthAnchor.constraint(equalTo: emulatorView.heightAnchor, multiplier: canvasRatio),

            // Joystick: centered horizontally between safe area left and emulator left
            joystick.centerXAnchor.constraint(equalTo: leftArea.centerXAnchor),
            joystick.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 80),
            joystick.widthAnchor.constraint(equalTo: view.heightAnchor, multiplier: 0.42),
            joystick.heightAnchor.constraint(equalTo: joystick.widthAnchor),

            // Numpad: centered in right panel, same width as joystick, top 48pt
            numpad.centerXAnchor.constraint(equalTo: rightArea.centerXAnchor),
            numpad.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 80),
            numpad.widthAnchor.constraint(equalTo: joystick.widthAnchor),
            numpad.heightAnchor.constraint(equalTo: numpad.widthAnchor, multiplier: 1.33),

            // Soft keys: flanking game screen at bottom
            lskButton.trailingAnchor.constraint(equalTo: emulatorView.leadingAnchor, constant: -6),
            lskButton.bottomAnchor.constraint(equalTo: emulatorView.bottomAnchor),
            lskButton.widthAnchor.constraint(equalToConstant: 68),
            lskButton.heightAnchor.constraint(equalToConstant: 40),

            rskButton.leadingAnchor.constraint(equalTo: emulatorView.trailingAnchor, constant: 6),
            rskButton.bottomAnchor.constraint(equalTo: emulatorView.bottomAnchor),
            rskButton.widthAnchor.constraint(equalToConstant: 68),
            rskButton.heightAnchor.constraint(equalToConstant: 40),

            // Form / List: full screen (overlays everything when visible)
            formView.topAnchor.constraint(equalTo: view.topAnchor),
            formView.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            formView.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            formView.bottomAnchor.constraint(equalTo: view.bottomAnchor),

            listView.topAnchor.constraint(equalTo: view.topAnchor),
            listView.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            listView.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            listView.bottomAnchor.constraint(equalTo: view.bottomAnchor),

            // Back button: top-left
            backButton.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 8),
            backButton.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor, constant: 12),
            backButton.heightAnchor.constraint(equalToConstant: 40),
        ])

        // Game screen rounded corners + border
        emulatorView.layer.cornerRadius = 8
        emulatorView.clipsToBounds = true
        emulatorView.layer.borderColor = UIColor(white: 1, alpha: 0.12).cgColor
        emulatorView.layer.borderWidth = 1

        view.bringSubviewToFront(formView)
        view.bringSubviewToFront(listView)
        view.bringSubviewToFront(backButton)
        view.bringSubviewToFront(closeTabButton)
    }

    private func makeDirectionalPad() -> JarBoxDirectionalPad {
        let pad = JarBoxDirectionalPad(frame: .zero)
        pad.visibleToken = { [weak self] in
            guard let self, self.ownsVisibleGameSession() else { return nil }
            return self.gameSessionToken
        }
        pad.onTransition = { [weak self] token, previous, next in
            guard let self, token == self.gameSessionToken else { return }
            // Release before pressing the new direction; never retain both
            // directions just because a finger crossed the visual boundary.
            for code in previous.subtracting(next).sorted() { self.releaseDirection(code) }
            for code in next.subtracting(previous).sorted() { self.directionDown(code) }
        }
        return pad
    }

    private func directionDown(_ code: Int32) {
        guard ownsVisibleGameSession(), heldDirections.insert(code).inserted else { return }
        j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_PRESSED), code)
        if code != -5 {
            let timer = Timer(fireAt: Date(timeIntervalSinceNow: 0.36), interval: 0.085,
                              target: self, selector: #selector(repeatDirection(_:)),
                              userInfo: code, repeats: true)
            directionTimers[code] = timer
            RunLoop.main.add(timer, forMode: .common)
        }
    }

    @objc private func repeatDirection(_ timer: Timer) {
        guard let code = timer.userInfo as? Int32, heldDirections.contains(code),
              directionTimers[code] === timer, ownsVisibleGameSession() else {
            timer.invalidate()
            return
        }
        j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_REPEATED), code)
    }

    private func releaseDirection(_ code: Int32) {
        directionTimers.removeValue(forKey: code)?.invalidate()
        if heldDirections.remove(code) != nil {
            j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_RELEASED), code)
        }
    }

    private func cancelGameInput() {
        formView.cancelAutomaticTextFocus()
        directionalPad?.cancelGameInput()
        for code in Array(heldDirections) { releaseDirection(code) }
        for code in heldSoftKeys {
            j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_RELEASED), code)
        }
        heldSoftKeys.removeAll()
        lskButton.backgroundColor = UIColor(white: 0.12, alpha: 1)
        rskButton.backgroundColor = UIColor(white: 0.12, alpha: 1)
        joystickView?.cancelGameInput()
        numpadView?.cancelGameInput()
        emulatorView.cancelGameInput()
    }

    private func setPadMode(_ mode: PadMode) {
        guard ownsVisibleGameSession(), padMode != mode else { return }
        cancelGameInput()
        padMode = mode
        sessionLibrary?.rememberPadMode(mode, for: jarPath)
        applyPadMode()
    }

    private func applyPadMode() {
        guard let panel = portraitPanel else { return }
        let canvasIsVisible = !emulatorView.isHidden
        let padIsVisible = canvasIsVisible && padMode != .hidden
        panel.isHidden = !padIsVisible
        // Keep Stop and Back-to-Library reachable on MIDP Forms/Lists too.
        // A hidden canvas is not the same as a finished JVM session.
        screenMenu.isHidden = false
        directionalPad?.isHidden = padMode != .directions
        numpadView?.isHidden = padMode != .numbers
        if !padIsVisible { directionalPad?.cancelGameInput() }
        portraitPanelCollapsedHeight?.isActive = false
        portraitControlsHeight?.isActive = false
        portraitCanvasAspect?.isActive = false
        portraitDirectionBottom?.isActive = false
        portraitNumberBottom?.isActive = false
        portraitControlsHeight?.constant = padMode == .numbers ? 156 : 120
        if padIsVisible {
            portraitControlsHeight?.isActive = true
            portraitCanvasAspect?.isActive = true
            portraitDirectionBottom?.isActive = padMode == .directions
            portraitNumberBottom?.isActive = padMode == .numbers
        } else {
            portraitPanelCollapsedHeight?.isActive = true
        }
        let keyboard = UIMenu(title: "Kiểu bàn phím", children: [
            UIAction(title: "Phím điều hướng", state: padMode == .directions ? .on : .off) { [weak self] _ in self?.setPadMode(.directions) },
            UIAction(title: "Phím số", state: padMode == .numbers ? .on : .off) { [weak self] _ in self?.setPadMode(.numbers) },
            UIAction(title: "Ẩn phím · màn hình lớn", state: padMode == .hidden ? .on : .off) { [weak self] _ in self?.setPadMode(.hidden) }
        ])
        let proxy = UIMenu(title: "Proxy", children: [UIDeferredMenuElement.uncached { [weak self] completion in
            guard let self else { completion([]); return }
            let key = JarBoxProxyProfiles.tabKey(path: self.jarPath, cloneID: self.cloneID)
            let selected = JarBoxProxyProfiles.selection(for: key)
            var actions: [UIMenuElement] = [
                UIAction(title: "Không dùng", state: selected == nil ? .on : .off) { _ in
                    JarBoxProxyProfiles.select(nil, for: key)
                }
            ]
            actions += JarBoxProxyProfiles.all().map { profile in
                UIAction(title: profile.name, state: selected == profile.id ? .on : .off) { _ in
                    JarBoxProxyProfiles.select(profile.id, for: key)
                }
            }
            actions.append(UIAction(title: "Chỉ lưu cấu hình · chưa định tuyến", attributes: .disabled) { _ in })
            completion(actions)
        }])
        let delete = UIDeferredMenuElement.uncached { [weak self] completion in
            guard let self else { completion([]); return }
            let enabled = self.cloneID != nil && self.ownsVisibleGameSession() &&
                self.startupWatchdog == nil && !self.gameStopRequested &&
                self.sessionLibrary?.tabMutationInProgress == false
            completion([UIAction(title: "Xóa tab hiện tại", image: UIImage(systemName: "trash"),
                attributes: enabled ? .destructive : [.destructive, .disabled]) { [weak self] _ in
                self?.removeCurrentTabTapped()
            }])
        }
        screenMenu.menu = UIMenu(children: [keyboard, proxy, delete])
    }

    @objc private func closeTabTapped() {
        guard gameStopRequested || sessionLibrary?.tabMutationInProgress != true else { return }
        requestGameStop(reason: "close_tab")
    }

    // Called only when a visible controller has no live native owner. The
    // completion runs after UIKit has relinquished the old presentation.
    private func dismissEndedGame() {
        guard !holdsNativeGameSession(), !endedTabDismissalInFlight else { return }
        endedTabDismissalInFlight = true
        rememberTabScrollOffset()
        let library = sessionLibrary
        let path = jarPath
        let closing = cloneID
        library?.beginGameTabTransition(from: viewIfLoaded)
        library?.managedGameDidEnd(self)
        let finish = { [weak self, weak library] in
            guard let self else {
                library?.finishGameTabTransitionIfIdle()
                return
            }
            self.dismiss(animated: false) { [weak library] in
                library?.openNextRunningTabAfterExit(path: path, closing: closing)
                library?.finishGameTabTransitionIfIdle()
            }
        }
        if let modal = presentedViewController {
            modal.dismiss(animated: false, completion: finish)
        } else { finish() }
    }

    // A hung JVM cannot safely have its singleton flag cleared while Java
    // threads still hold pointers into its heap. Offer a *confirmed*
    // process-level escape hatch rather than a fake view dismissal.
    private func showStuckSessionRecovery() {
        guard stopRecoveryAvailable, stopRecoveryAlert == nil,
              holdsNativeGameSession(), viewIfLoaded?.window != nil,
              !isBeingDismissed else { return }
        let phase = jvm_bridge_session_phase()
        let alert = UIAlertController(
            title: "Game chưa dừng hẳn",
            message: "JVM vẫn đang hoạt động hoặc dọn dẹp (pha \(phase)). " +
                     "Bạn có thể tiếp tục chờ, hoặc đóng hẳn JarBox để giải phóng " +
                     "phiên kẹt. Không thể mở chồng JVM khác khi phiên này còn sống.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Tiếp tục chờ", style: .cancel))
        alert.addAction(UIAlertAction(title: "Buộc đóng JarBox", style: .destructive) { [weak self] _ in
            self?.confirmEmergencyExit()
        })
        stopRecoveryAlert = alert
        if let previous = presentedViewController {
            previous.dismiss(animated: false) { [weak self] in
                guard let self, self.holdsNativeGameSession(), self.view.window != nil else { return }
                self.present(alert, animated: true)
            }
        } else {
            present(alert, animated: true)
        }
    }

    private func confirmEmergencyExit() {
        guard jvm_bridge_session_is_active() != 0 else { return }
        // A stale confirmation must not kill a newly launched game/clone.
        let expectedToken = gameSessionToken != 0
            ? gameSessionToken : jvm_bridge_session_token()
        guard expectedToken != 0 else { return }
        let alert = UIAlertController(
            title: "Đóng toàn bộ JarBox?",
            message: "Chỉ dùng nếu game kẹt không thể dừng. Dữ liệu chưa lưu " +
                     "có thể mất. JarBox sẽ tắt hoàn toàn và cần được mở lại.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Không", style: .cancel))
        alert.addAction(UIAlertAction(title: "Đóng JarBox ngay", style: .destructive) { _ in
            guard jvm_bridge_session_token() == expectedToken else { return }
            NSLog("[JarBoxVM][Lifecycle] confirmed_hard_process_exit phase=%d",
                  jvm_bridge_session_phase())
            // A process stop releases all VM threads/sockets, unlike
            // unsafely clearing the session flag of an active JVM.
            Darwin.exit(0)
        })
        present(alert, animated: true)
    }

    // Shared, on-demand CPU snapshot for both diagnostics. Never polled.
    private func readDiagnosticCPU() -> (Bool, JarBoxCpuSnapshot) {
        var snapshot = JarBoxCpuSnapshot()
        let ok = jvm_bridge_cpu_snapshot_for_token(gameSessionToken, &snapshot) != 0
        return (ok, snapshot)
    }

    // MARK: - Soft keys

    @objc private func softKeyDown(_ sender: UIButton) {
        guard ownsVisibleGameSession(), heldSoftKeys.insert(Int32(sender.tag)).inserted else { return }
        softKeyHaptic.impactOccurred(intensity: 0.6)
        j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_PRESSED), Int32(sender.tag))
        sender.backgroundColor = UIColor(white: 0.30, alpha: 1)
    }

    @objc private func softKeyUp(_ sender: UIButton) {
        guard heldSoftKeys.remove(Int32(sender.tag)) != nil else { return }
        j2me_input_post_key_for_token(gameSessionToken, Int32(J2ME_INPUT_KEY_RELEASED), Int32(sender.tag))
        sender.backgroundColor = UIColor(white: 0.12, alpha: 1)
    }

    // ============================================================
    // MARK: - Game lifecycle
    // ============================================================

    private func startGame() {
        guard !didStartGame else { return }
        didStartGame = true
        startupBeganAt = ProcessInfo.processInfo.systemUptime
        NSLog("[J2ME Treo] Game view appeared; scheduling JVM startup")

        guard let resRoot = Bundle.main.resourcePath,
              ["minijvm_rt.jar", "j2me_api.jar"].allSatisfy({
                  FileManager.default.isReadableFile(atPath: resRoot + "/" + $0)
              }),
              FileManager.default.isReadableFile(atPath: jarPath) else {
            showLaunchFailure("The game JAR or a bundled Java runtime file is missing.")
            return
        }

        // Reserve this worker's token together with its native slot. The
        // background launcher never reads a token that might belong to B.
        var acquiredToken: UInt64 = 0
        let admissionStarted = ProcessInfo.processInfo.systemUptime
        let admission = jarPath.withCString {
            jvm_bridge_try_begin_session_for_jar($0, &acquiredToken)
        }
        startupAdmissionMs = String(format: "%.1f", (ProcessInfo.processInfo.systemUptime - admissionStarted) * 1000)
        guard admission == 1, acquiredToken != 0 else {
            if admission == -2 {
                showLaunchFailure("RAM khả dụng quá thấp hoặc iOS vừa cảnh báo thiếu bộ nhớ. Hãy thử lại sau khi RAM phục hồi.")
            } else if admission == -1 {
                showLaunchFailure("Game 3D hoặc game chưa xác định chỉ được chạy riêng. Hãy dừng tất cả tab đang chạy trước khi mở game này.")
            } else {
                showBlockedSessionAlert()
            }
            return
        }
        JarBoxBackgroundDiagnostics.recordIncident("launch_admitted", token: acquiredToken)
        ownsJVMSession = true
        gameSessionToken = acquiredToken
        emulatorView.inputSessionToken = acquiredToken
        joystickView?.inputSessionToken = acquiredToken
        numpadView?.inputSessionToken = acquiredToken
        bindGameFrameView(emulatorView, token: acquiredToken)
        j2me_render_set_afk_suspended(0)
        j2me_render_set_flush_callback(flushCallback)
        j2me_render_set_owned_flush_callback(ownedFlushCallback)
        j2me_ui_set_callback(gameUICallback)
        j2me_ui_set_owned_callback(ownedGameUICallback)
        activeGameViewController = self

        // Copy plain values on the main actor; the VM worker never reads the view controller.
        let gamePath = jarPath
        let instanceCloneID = cloneID
        let width = Int32(canvasWidth)
        let height = Int32(canvasHeight)
        let scale = Int32(render3dScale)
        let fps = Int32(fpsLimit)
        // Captured before the async worker starts. A recycled controller
        // reference or a late main-queue completion cannot inherit B's token.
        let launchingToken = gameSessionToken
        let worker = DispatchWorkItem { [weak self] in
            let failure = GameViewController.runMIDlet(
                resRoot: resRoot, jarPath: gamePath, width: width,
                height: height, scale: scale, fps: fps,
                cloneID: instanceCloneID, token: launchingToken
            )
            DispatchQueue.main.async { [weak self] in
                guard let self, self.ownsJVMSession,
                      self.gameSessionToken == launchingToken,
                      launchingToken != 0 else { return }
                JarBoxBackgroundDiagnostics.recordIncident(failure == nil ? "worker_returned" : "worker_failed", token: launchingToken)
                // The native worker has already finished/unregistered A.
                // If B acquired the global slot meanwhile, A's late UIKit
                // cleanup must not reset B's Treo or render state.
                // A failed finish may leave a live slot (e.g. undrained
                // callbacks). Keep its controller and recovery identity.
                if jvm_bridge_session_is_active_for_token(launchingToken) != 0 {
                    self.gameStopRequested = true
                    self.stopRecoveryAvailable = true
                    self.finishStartupWatchdog()
                    self.sessionLibrary?.managedGameDidEnd(self)
                    self.showStuckSessionRecovery()
                    return
                }
                // A zero implicit token can also mean several parked VMs.
                // This worker's token is retired; only an empty registry
                // authorizes legacy process-wide Treo/renderer resets.
                let mayResetNative = jvm_bridge_active_session_count() == 0
                unbindGameFrameView(token: launchingToken)
                self.emulatorView.clearPendingGameFrame()
                self.cancelGameInput()
                // Hidden managed tabs have no UIKit destination. Their
                // completion must not dismiss or reset a different tab.
                if self.sessionLibrary != nil && self.libraryIsPresented {
                    self.stopEscalationWork?.cancel()
                    self.stopRescueWork?.cancel()
                    self.alertTimeoutWork?.cancel()
                    self.finishStartupWatchdog()
                    self.parkedTreoActive = false
                    self.ownsJVMSession = false
                    self.gameSessionToken = 0
                    self.libraryIsPresented = false
                    self.sessionLibrary?.managedGameDidEnd(self)
                    if let failure {
                        NSLog("[JarBoxVM][Lifecycle] managed parked session exited: %@", failure)
                    }
                    return
                }
                self.ownsJVMSession = false
                self.gameSessionToken = 0
                self.sessionLibrary?.managedGameDidEnd(self)
                if !mayResetNative && self.sessionLibrary == nil {
                    self.parkedTreoActive = false
                    self.parkedStartedAt = nil
                    self.parkedCPUStart = nil
                    self.stopEscalationWork?.cancel()
                    self.stopRescueWork?.cancel()
                    self.finishStartupWatchdog()
                    return
                }
                if !mayResetNative {
                    // Managed foreground A exited while another native
                    // owner exists. Never reset process-wide diagnostics.
                    self.stopEscalationWork?.cancel()
                    self.stopRescueWork?.cancel()
                    self.alertTimeoutWork?.cancel()
                    self.finishStartupWatchdog()
                    if !self.gameStopRequested, let failure {
                        self.showLaunchFailure(failure)
                    } else {
                        self.dismissEndedGame()
                    }
                    return
                }
                self.stopEscalationWork?.cancel()
                self.stopEscalationWork = nil
                self.stopRescueWork?.cancel()
                self.stopRescueWork = nil
                self.stopParkedTreo()
                self.finishStartupWatchdog()
                if self.libraryIsPresented {
                    // Close the parked library *before* dismissing its presenting
                    // game controller. A live VM must never be abandoned behind UI.
                    self.libraryIsPresented = false
                    if let overlay = self.presentedViewController {
                        overlay.dismiss(animated: false) { [weak self] in
                            self?.dismiss(animated: false)
                        }
                    } else {
                        self.dismiss(animated: false)
                    }
                    if let failure {
                        NSLog("[JarBoxVM][Lifecycle] parked session exited: %@", failure)
                    }
                } else if self.gameStopRequested {
                    self.dismissEndedGame()
                } else if let failure {
                    self.showLaunchFailure(failure)
                } else {
                    self.dismissEndedGame()
                }
            }
        }
        let watchdog = DispatchWorkItem { [weak self] in
            guard let self, self.ownsJVMSession, !self.gameStopRequested,
                  !self.startupTimeoutShown, self.startupWatchdog != nil,
                  self.gameSessionToken == launchingToken else { return }
            self.startupTimeoutShown = true
            JarBoxFlightRecorder.shared.event("startup_timeout", token: launchingToken)
            NSLog("[JarBoxVM][Lifecycle] startup_no_frame=20s phase=%d",
                  jvm_bridge_session_phase())
            guard self.presentedViewController == nil else { return }
            let alert = UIAlertController(
                title: "Game khởi động lâu",
                message: "Sau 20 giây JarBox chưa nhận được hình. " +
                         "Bạn có thể tiếp tục chờ hoặc hủy an toàn mà không phải tắt ứng dụng.",
                preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "Tiếp tục chờ", style: .cancel))
            alert.addAction(UIAlertAction(title: "Hủy game", style: .destructive) {
                [weak self] _ in self?.requestGameStop(reason: "startup_timeout")
            })
            self.present(alert, animated: true)
        }
        startupWatchdog = watchdog
        backButton.isEnabled = false
        closeTabButton.accessibilityLabel = "Hủy khởi động game"
        DispatchQueue.main.asyncAfter(deadline: .now() + 20, execute: watchdog)
        // Dedicated lifetime thread: never change a shared GCD worker's QoS.
        let runner = Thread {
            jvm_bridge_mark_dedicated_runner()
            worker.perform()
        }
        runner.name = "JarBox MIDlet"
        runner.qualityOfService = .userInitiated
        runner.start()
    }

    private func finishStartupWatchdog(readySurface: String? = nil) {
        if let began = startupBeganAt, let readySurface {
            let now = ProcessInfo.processInfo.systemUptime
            let elapsedMs = (now - began) * 1000
            startupFirstSurface = String(format: "%@ %.1fms", readySurface, elapsedMs)
            let requestedMs = startupRequestedAt.map { (now - $0) * 1000 }
            if let requestedMs {
                startupRequestToSurface = String(format: "%.1fms", requestedMs)
            }
            // A single structured, non-durable sample per launch. Measure
            // accepted surface, not login readiness or physical scan-out.
            let requestField = requestedMs.map { String(format: "%.1f", $0) } ?? "unknown"
            JarBoxFlightRecorder.shared.nativeSample(
                "event=startup_surface token=\(gameSessionToken) surface=\(readySurface) uptime_ms=\(String(format: "%.3f", now * 1000)) admission_ms=\(startupAdmissionMs) launch_to_surface_ms=\(String(format: "%.1f", elapsedMs)) request_to_surface_ms=\(requestField)")
            NSLog("[JarBoxVM][Startup] first_surface=%@", startupFirstSurface)
            JarBoxBackgroundDiagnostics.recordIncident("first_surface", token: gameSessionToken)
        }
        startupBeganAt = nil
        startupWatchdog?.cancel()
        startupWatchdog = nil
        if !gameStopRequested {
            backButton.isEnabled = true
            closeTabButton.accessibilityLabel = "Dừng tab"
        }
        gameTabStateDidChange()
    }

    private func showBlockedSessionAlert() {
        if sessionLibrary != nil {
            showLaunchFailure("Không còn slot JVM trống. Hãy quay về thư viện và chọn tab.")
            return
        }
        let blockedToken = jvm_bridge_session_token()
        let alert = UIAlertController(
            title: "Phiên JVM cũ chưa kết thúc",
            message: "JVM của game trước vẫn còn hoạt động (pha \(jvm_bridge_session_phase())). " +
                     "Chờ thêm sẽ không giải quyết được nếu luồng Java bị treo. " +
                     "Hãy thử ngắt phiên cũ; nếu vẫn kẹt, đóng hẳn JarBox.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Ngắt phiên cũ", style: .default) { [weak self] _ in
            let signalled = jvm_bridge_request_stop_for_token(blockedToken)
            DispatchQueue.global(qos: .userInitiated).async {
                let result = signalled != 0
                    ? jvm_bridge_interrupt_active_threads_for_token(blockedToken) : 0
                NSLog("[JarBoxVM][Lifecycle] blocked_slot_interrupt=%d", result)
            }
            self?.dismiss(animated: false)
        })
        alert.addAction(UIAlertAction(title: "Đóng", style: .cancel) { [weak self] _ in
            self?.dismiss(animated: false)
        })
        alert.addAction(UIAlertAction(title: "Buộc đóng JarBox", style: .destructive) { [weak self] _ in
            self?.confirmEmergencyExit()
        })
        present(alert, animated: true)
    }

    private func showLaunchFailure(_ message: String) {
        NSLog("[J2ME Treo] Launch failed: %@", message)
        guard view.window != nil else { return }
        let alert = UIAlertController(title: "Không thể mở game", message: message,
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Sao chép lỗi", style: .default) { _ in
            UIPasteboard.general.string = message
        })
        alert.addAction(UIAlertAction(title: "Đóng", style: .cancel) { [weak self] _ in
            self?.dismissEndedGame()
        })
        // A startup-timeout alert may still be open when the Java worker
        // fails; dismiss it first so the real Java error is not hidden.
        if let existing = presentedViewController {
            existing.dismiss(animated: false) { [weak self] in
                guard let self, self.view.window != nil else { return }
                self.present(alert, animated: true)
            }
        } else {
            present(alert, animated: true)
        }
    }

    nonisolated private static func noteStartupPhase(_ phase: String, since started: TimeInterval, token: UInt64) {
        let ms = (ProcessInfo.processInfo.systemUptime - started) * 1000
        JarBoxFlightRecorder.shared.nativeSample(
            "event=startup_phase token=\(token) phase=\(phase) ms=\(String(format: "%.1f", ms))")
        let prior = jvm_bridge_push_java_thread_token(token)
        defer { jvm_bridge_pop_java_thread_token(prior) }
        String(format: "startup_%@_ms=%.1f", phase, ms).withCString { jvm_bridge_note_net_trace($0) }
    }

    nonisolated private static func runMIDlet(resRoot: String, jarPath: String,
                                              width: Int32, height: Int32,
                                              scale: Int32, fps: Int32,
                                              cloneID: UUID? = nil,
                                              token: UInt64) -> String? {
        // Every bridge operation is guarded by THIS worker's admission
        // token, not the most recently launched/visible tab.
        defer { _ = jvm_bridge_finish_session_for_token(token) }
        guard jvm_bridge_is_stop_requested_for_token(token) == 0 else { return "Game startup cancelled." }
        let docs = NSSearchPathForDirectoriesInDomains(
            .documentDirectory, .userDomainMask, true).first ?? NSTemporaryDirectory()
        let storageStarted = ProcessInfo.processInfo.systemUptime
        let saveRoot: String
        do {
            saveRoot = try JarBoxGameStorage.prepareRoot(jarPath: jarPath,
                                                         documents: docs, cloneID: cloneID)
        } catch {
            NSLog("[JarBoxStorage] save root preparation failed: %@", error.localizedDescription)
            return "Không thể mở dữ liệu lưu an toàn: " + error.localizedDescription
        }
        // Metadata-only audit. The RMS records themselves remain unchanged.
        JarBoxGameStorage.appendSettingEvent(jarPath: jarPath, documents: docs,
                                            event: "SESSION_START", cloneID: cloneID)

        guard jvm_bridge_is_stop_requested_for_token(token) == 0 else { return "Game startup cancelled." }
        noteStartupPhase("storage", since: storageStarted, token: token)
        NSLog("[J2ME Treo] Entering JVM initialization")
        let initStarted = ProcessInfo.processInfo.systemUptime
        let initResult = jvm_bridge_init_for_token(token, resRoot, saveRoot,
                                                    jarPath, width, height, scale, fps)
        noteStartupPhase("vm_init", since: initStarted, token: token)
        NSLog("[J2ME Treo] JVM initialization returned %d", initResult)
        if initResult == -12 {
            return "RAM khả dụng đã giảm trong lúc khởi động. JVM mới chưa được cấp phát."
        }
        guard initResult == 0 else { return "Java runtime initialization failed (\(initResult))." }
        if jvm_bridge_is_stop_requested_for_token(token) != 0 {
            NSLog("[JarBoxVM][Lifecycle] cancelled after JVM init, before MIDlet start")
            _ = jvm_bridge_destroy_for_token(token)
            return "Game startup cancelled."
        }

        NSLog("[J2ME Treo] Entering MIDlet runner")
        let runResult = jvm_bridge_run_midlet_for_token(token, jarPath)
        JarBoxFlightRecorder.shared.event("close_runner_returned", token: token)
        NSLog("[J2ME Treo] MIDlet runner returned %d; cleaning up", runResult)
        let javaError = String(cString: jvm_bridge_last_error_for_token(token))
        let nsoInitTrace = String(cString: jvm_bridge_nso_init_trace_for_token(token))
        let closeStarted = ProcessInfo.processInfo.systemUptime
        _ = jvm_bridge_destroy_for_token(token)
        let closeMS = (ProcessInfo.processInfo.systemUptime - closeStarted) * 1000
        NSLog("[JarBoxClose] native_destroy_ms=%.3f token=%llu", closeMS, token)
        JarBoxFlightRecorder.shared.event("close_native_destroy_returned", token: token)
        JarBoxGameStorage.appendSettingEvent(jarPath: jarPath, documents: docs,
                                            event: "SESSION_END", value: String(runResult),
                                            cloneID: cloneID)
        NSLog("[J2ME Treo] JVM cleanup complete")
        if runResult == 0 { return nil }
        return "Game execution failed (\(runResult))." +
            (javaError.isEmpty ? " Xem [MIDletRunner] trong log để xác định lỗi." :
                "\n\nLỗi Java: " + javaError) +
            (nsoInitTrace.isEmpty ? "" : "\n\nNSOInit: " + nsoInitTrace)
    }

    private func requestGameStop(reason: String) {
        guard ownsJVMSession else {
            if !libraryIsPresented { dismissEndedGame() }
            return
        }
        if gameStopRequested {
            showStuckSessionRecovery()
            return
        }
        rememberTabScrollOffset()
        gameStopRequested = true
        JarBoxFlightRecorder.shared.event("stop_requested", token: gameSessionToken)
        tabAddButton.isEnabled = false
        tabRemoveButton.isEnabled = false
        backButton.isEnabled = false
        closeTabButton.accessibilityLabel = "Đang dừng game"
        NSLog("[JarBoxVM][Lifecycle] cancel_requested reason=%@ phase=%d",
              reason, jvm_bridge_session_phase())
        finishStartupWatchdog()
        cancelGameInput()
        // Leave Close usable: another tap opens stuck-session recovery.
        // Scope stop to THIS game so a late callback cannot stop a clone.
        let token = gameSessionToken
        _ = jvm_bridge_request_stop_for_token(token)
        JarBoxFlightRecorder.shared.event("close_stop_signal_returned", token: token)
        sessionLibrary?.managedGameDidRequestStop(self)

        // Cooperative stop first; interrupt the still-running Java threads
        // only after a grace period, on a background queue.
        let escalate = DispatchWorkItem { [weak self] in
            guard let self, self.gameStopRequested, self.ownsJVMSession else { return }
            DispatchQueue.global(qos: .userInitiated).async {
                let interrupted = jvm_bridge_interrupt_active_threads_for_token(token)
                NSLog("[JarBoxVM][Lifecycle] cancel_escalation result=%d token=%llu",
                      interrupted, token)
            }
        }
        stopEscalationWork = escalate
        DispatchQueue.main.asyncAfter(deadline: .now() + 2, execute: escalate)

        // NEVER dismiss a live JVM after an arbitrary timeout. Previously
        // the 7-second UI rescue hid the active worker behind the library,
        // leaving no way to stop it and blocking every subsequent game.
        let rescue = DispatchWorkItem { [weak self] in
            guard let self, self.gameStopRequested, self.ownsJVMSession else { return }
            NSLog("[JarBoxVM][Lifecycle] stop_pending_recovery phase=%d",
                  jvm_bridge_session_phase())
            self.stopRecoveryAvailable = true
            self.showStuckSessionRecovery()
        }
        stopRescueWork = rescue
        DispatchQueue.main.asyncAfter(deadline: .now() + 7, execute: rescue)
    }

    /// A parked tab keeps its immutable token while another tab is focused.
    /// Never decide whether A is alive by comparing against B's foreground.
    func ownsLiveGameSession(for path: String? = nil) -> Bool {
        ownsJVMSession && !gameStopRequested && gameSessionToken != 0 &&
        jvm_bridge_session_is_active_for_token(gameSessionToken) != 0 &&
        (path == nil || path == jarPath)
    }

    // Only the same live, parked native session is eligible for last-tab resume.
    var parkedSessionToken: UInt64? {
        guard libraryIsPresented, parkedTreoActive, ownsLiveGameSession() else { return nil }
        return gameSessionToken
    }

    /// Path alone does not identify a tab: clones share one original JAR.
    func ownsLiveInstance(for path: String, cloneID candidate: UUID?) -> Bool {
        ownsLiveGameSession(for: path) && candidate == cloneID
    }

    // Only the current visible native token may receive physical UIKit
    // screen actions. The callback's heap generation is checked separately.
    func ownsVisibleGameSession() -> Bool {
        ownsLiveGameSession() &&
        !libraryIsPresented &&
        jvm_bridge_visible_session_token() == gameSessionToken
    }

    func holdsNativeGameSession(for path: String? = nil) -> Bool {
        ownsJVMSession && gameSessionToken != 0 &&
        jvm_bridge_session_is_active_for_token(gameSessionToken) != 0 &&
        (path == nil || path == jarPath)
    }

    // Include STARTING and STOPPING until native retirement.
    var nativeSessionToken: UInt64? {
        holdsNativeGameSession() ? gameSessionToken : nil
    }

    func requestStopForTabMutation(expectedToken: UInt64) -> Bool {
        guard libraryIsPresented, nativeSessionToken == expectedToken else { return false }
        if gameStopRequested { return true }
        guard parkedSessionToken == expectedToken else { return false }
        stopParkedGame()
        return true
    }

    func holdsNativeInstance(for path: String, cloneID candidate: UUID?) -> Bool {
        holdsNativeGameSession(for: path) && candidate == cloneID
    }

    // Every tab owns its own automatic Sleep intent. Native presentation
    // remains gated while Java acknowledges the eligible Canvas.
    // No per-tab timer or artificial game-loop slowdown.
    func sceneSuspendGameInput() {
        if ownsVisibleGameSession() { cancelGameInput() }
    }

    private func startParkedTreo() {
        guard ownsLiveGameSession(), !parkedTreoActive else { return }
        // A library is not a visible JVM: all running games must stay
        // parked. This is separate from the Treo CPU-reduction mechanism.
        guard jvm_bridge_park_session(gameSessionToken) != 0 else {
            NSLog("[JarBoxVM][ParkTreo] refused stale/foreign owner token=%llu",
                  gameSessionToken)
            return
        }
        let mode = treo_park_begin_for_token(gameSessionToken, 0)
        guard mode != 0 else {
            // Native owner stopped during park. Do not dismiss a controller
            // merely because the previous park operation revoked its focus.
            _ = jvm_bridge_focus_session(gameSessionToken)
            return
        }
        parkedTreoActive = true
        JarBoxFlightRecorder.shared.event("park_entered", token: gameSessionToken)
        parkedStartedAt = ProcessInfo.processInfo.systemUptime
        parkedCPUStart = treo_process_cpu_seconds()
        NSLog("[JarBoxVM][ParkTreo] enabled token=%llu mode=%d",
              gameSessionToken, mode)
    }

    /// Values attributable to this parked session's active Treo interval.
    /// Process-wide CPU/thermal/battery belong in the *global* JarBox menu,
    /// never under an individual JAR's resource consumption.
    /// On-demand, read-only report. No new sampling timer or game hook.
    func showDeepHeadlessReport(from presenter: UIViewController?) {
        guard let presenter, presenter.presentedViewController == nil else { return }
        JarBoxBackgroundDiagnostics.showLog(from: presenter, current: deepHeadlessReport())
    }

    func deepHeadlessReport() -> String {
        var lines = ["JARBOX_ULTRASLEEP v1",
            "build=" + (Bundle.main.object(forInfoDictionaryKey: "JarBoxBuildCommit") as? String ?? "unknown"),
            "session=\(gameSessionToken) parked=\(parkedTreoActive ? 1 : 0)"]
        var treo = JarBoxTreoSnapshot()
        if jvm_bridge_energy_status_for_token(gameSessionToken, &treo) != 0 {
            lines.append("sleep_requested=\(treo.sleep_requested) sleep_active=\(treo.sleep_active) pressure=\(treo.sleep_pressure) gc_period_ms=\(treo.sleep_gc_period_ms) budget_hits=\(treo.sleep_gc_budget_hits)")
            lines.append("gc_cycles=\(treo.gc_worker_cycles) gc_cpu_ns=\(treo.gc_worker_cpu_ns) gc_aborts=\(treo.gc_worker_aborts)")
            lines.append("paint_calls=\(treo.paint_calls) paint_cpu_ns=\(treo.paint_cpu_ns) requests=\(treo.repaint_requests)")
            lines.append("energy_enabled=\(treo.energy_enabled) java_background_live=\(treo.energy_java_utility)/\(treo.energy_java_live) gc_background_live=\(treo.energy_gc_utility)/\(treo.energy_gc_live) runner_background_live=\(treo.energy_runner_utility)/\(treo.energy_runner_live) eligible_started=\(treo.energy_eligible) normalized_default=\(treo.energy_normalized) already_low=\(treo.energy_already_low) skipped=\(treo.energy_skipped)")
            lines.append("qos_target=background idle_non_background=\(treo.energy_idle) pending=\(treo.energy_pending) error_live=\(treo.energy_error_live) utility_other=\(treo.energy_utility_other) normal=\(treo.energy_normal) excluded=\(treo.energy_excluded) unknown=\(treo.energy_unknown) waiting_total=\(treo.energy_waiting_total)")
            lines.append("network_qos_normal=\(treo.energy_network_normal)/\(treo.energy_network_live) policy=normal_after_transport")
            lines.append("energy_applies=\(treo.energy_applies) restores=\(treo.energy_restores) errors=\(treo.energy_errors) restore_errors=\(treo.energy_restore_errors) core_residency=unknown")
        } else { lines.append("session_snapshot=unavailable") }
        var heap: UInt64 = 0
        if jvm_bridge_status_heap_bytes_for_token(gameSessionToken, &heap) != 0 { lines.append("heap_sample_bytes=\(heap)") }
        let (ok, cpu) = readDiagnosticCPU()
        if ok {
            func window(_ name: String, _ v: JarBoxCpuWindow) -> String {
                guard v.valid != 0, v.elapsed_ns > 0 else { return "\(name)=unavailable" }
                let scale = 100.0 / Double(v.elapsed_ns)
                let process = v.process_ok != 0 ? String(format: "%.2f", Double(v.process_ns)*scale) : "?"
                let java = v.threads_ok != 0 ? String(format: "%.2f", Double(v.java_ns)*scale) : "?"
                let gc = v.threads_ok != 0 ? String(format: "%.2f", Double(v.gc_ns)*scale) : "?"
                let h = v.health
                let seconds = Double(v.elapsed_ns)/1e9
                let rate: (UInt64) -> String = { String(format: "%.2f", Double($0)/seconds) }
                let world = h.profile == 2 ? rate(h.world_ticks) : "unavailable"
                let auto = h.profile == 2 ? rate(h.auto_calls) : "unavailable"
                let screen = h.profile == 2 ? rate(h.screen_updates) : "unavailable"
                let known = h.profile >= 1 && h.profile <= 4
                let character = known ? String(h.character_updates) : "unavailable"
                let queued = known ? String(h.queue_calls) : "unavailable"
                return "\(name) seconds=\(seconds) process_cpu=\(process) java_cpu=\(java) gc_cpu=\(gc)\nhealth_\(name):profile=\(h.profile) world_ticks_s=\(world) screen_updates_s=\(screen) auto_strategy_calls_s=\(auto) character_updates=\(character) queue_calls=\(queued) rx_ops=\(h.rx_ops) tx_ops=\(h.tx_ops) rx_bytes=\(h.rx_bytes) tx_bytes=\(h.tx_bytes) rx_end_or_error=\(h.rx_end_or_error) tx_error=\(h.tx_error) connects_ok=\(h.connects_ok) connects_failed=\(h.connects_failed)"
            }
            lines += [window("visible",cpu.last_visible),window("last_sleep",cpu.last_treo),window("current",cpu.current)]
        }
        var health = JarBoxGameHealth()
        if jvm_bridge_health_snapshot_for_token(gameSessionToken, &health) != 0 {
            lines.append(JarBoxBackgroundDiagnostics.healthEvents(health, scope: "live_cumulative"))
        } else { lines.append("health_events_live=unavailable") }
        if health.exact_nick != 0 {
            var combat = [CChar](repeating: 0, count: 100_000)
            let ok = combat.withUnsafeMutableBufferPointer { buffer in
                jvm_bridge_combat_report_for_token(gameSessionToken, buffer.baseAddress, buffer.count)
            }
            if ok != 0 {
                lines.append(combat.withUnsafeBufferPointer { String(cString: $0.baseAddress!) })
            } else { lines.append("combat_recorder=unavailable_or_busy") }
        }
        lines.append("CPU 100%=one logical core; process includes all tabs; counters cumulative.")
        return lines.joined(separator: "\n")
    }

    func parkedSessionInformation() -> String {
        guard ownsLiveGameSession(for: jarPath), parkedTreoActive else {
            return "Phiên Java: không có phiên Treo đang hoạt động."
        }
        let seconds = max(0, ProcessInfo.processInfo.systemUptime - (parkedStartedAt ?? ProcessInfo.processInfo.systemUptime))
        var snapshot = JarBoxTreoSnapshot()
        let ok = jvm_bridge_treo_snapshot_for_token(gameSessionToken, &snapshot) != 0
        let mode = ok && snapshot.sleep_active != 0 ? "UltraSleep" : "Đang ẩn · chờ Canvas phù hợp"
        let deepIdle = ok && snapshot.sleep_active != 0 ? "Đã bật" : "Chưa kích hoạt"
        return [
            "Trạng thái: Đang chạy ẩn trong JarBox",
            "Treo: " + mode,
            "Thời gian Treo: " + String(format: "%.0f giây", seconds),
            "Display chờ theo sự kiện: " + deepIdle,
            "Phiên JVM: " + String(gameSessionToken),
            "CPU toàn tiến trình nằm trong Trạng thái; chưa đo riêng từng tab."
        ].joined(separator: "\n")
    }

    private func stopParkedTreo() {
        guard parkedTreoActive else { return }
        // The native session can finish before this controller's deferred
        // completion. Never reset Treo of an unrelated newly acquired tab.
        guard gameSessionToken != 0 &&
              jvm_bridge_session_is_active_for_token(gameSessionToken) != 0 else {
            parkedTreoActive = false
            parkedStartedAt = nil
            parkedCPUStart = nil
            return
        }
        parkedTreoActive = false
        let elapsed = parkedStartedAt.map {
            max(0.001, ProcessInfo.processInfo.systemUptime - $0)
        } ?? 0
        let cpuAtEnd = treo_process_cpu_seconds()
        let percent: String
        if let start = parkedCPUStart, start >= 0, cpuAtEnd >= start, elapsed > 0 {
            percent = String(format: "%.1f", 100 * (cpuAtEnd - start) / elapsed)
        } else {
            percent = "?"
        }
        parkedStartedAt = nil
        parkedCPUStart = nil
        // One owner transaction disables the guard, restores normal GC,
        // wakes Display, and requests a redraw before the next frame.
        // A late UIKit resume completion must not wake a game after lock.
        if jvm_bridge_visible_session_token() != gameSessionToken || jvm_bridge_scene_is_active() != 0 {
            _ = treo_park_end_for_token(gameSessionToken)
        }
        JarBoxFlightRecorder.shared.event("park_exited", token: gameSessionToken)
        NSLog("[JarBoxVM][ParkTreo] disabled elapsed=%.1fs process_CPU=%@%%", elapsed, percent)
    }

    /// Safe one-slot library multitasking. The game keeps its Java state,
    /// sockets and threads, while the *full Treo* pipeline reduces offscreen
    /// drawing and GC overhead. This does not grant iOS background execution
    /// or start another miniJVM.
    // Do not bypass startup readiness or dismiss a MIDP alert.
    func parkAfterSettingsRestart() {
        guard ownsLiveGameSession(), startupWatchdog == nil,
              viewIfLoaded?.window != nil, !libraryIsPresented,
              !isBeingDismissed, !isBeingPresented,
              viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
              presentedViewController == nil else { return }
        openLibraryKeepingGame()
    }

    @objc private func openLibraryKeepingGame() {
        guard ownsJVMSession else {
            dismissEndedGame()
            return
        }
        if gameStopRequested {
            showStuckSessionRecovery()
            return
        }
        guard ownsLiveGameSession(), !libraryIsPresented, presentedViewController == nil else { return }
        // Only Close cancels startup. Minimize cannot hide a half-initialized JVM.
        if startupWatchdog != nil { return }
        // Token-scoped visitor returns -1 unless this owner is RUNNING.
        guard treo_mode_for_token(gameSessionToken) >= 0 else { return }
        cancelGameInput()

        // Both managed and legacy libraries require a successful native
        // park before hiding the game's only visible destination.
        startParkedTreo()
        guard parkedTreoActive else { return }
        rememberTabScrollOffset()
        finishStartupWatchdog()

        if let library = sessionLibrary {
            libraryIsPresented = true
            alertTimeoutWork?.cancel()
            alertTimeoutWork = nil
            unbindGameFrameView(token: gameSessionToken)
            emulatorView.clearPendingGameFrame()
            if activeGameViewController === self { activeGameViewController = nil }
            let switchTab = requestedTabSwitch
            if switchTab != nil { library.beginGameTabTransition(from: viewIfLoaded) }
            dismiss(animated: false) { [weak self, weak library] in
                defer { library?.finishGameTabTransitionIfIdle() }
                guard let self else { return }
                library?.managedGameDidPark(self)
                library?.rememberExitedGameTab(self)
                switchTab?()
            }
            return
        }

        let library = AppsListViewController()
        library.parkedGameController = self
        let navigation = JarBoxLibraryNavigationController(rootViewController: library)
        navigation.modalPresentationStyle = .fullScreen
        // Match the main library, not UIKit's default bright navigation bar.
        let appearance = UINavigationBarAppearance()
        appearance.configureWithOpaqueBackground()
        appearance.backgroundColor = AnimatedBackgroundView.backgroundGray
        appearance.shadowColor = .clear
        appearance.titleTextAttributes = [.foregroundColor: UIColor.white]
        navigation.navigationBar.standardAppearance = appearance
        navigation.navigationBar.scrollEdgeAppearance = appearance
        navigation.navigationBar.tintColor = .white

        libraryIsPresented = true
        // Reuse Treo, not the old mode-1-only offscreen path. The library
        // itself performs no recurring CPU sampling or background animation.
        unbindGameFrameView(token: gameSessionToken)
        emulatorView.clearPendingGameFrame()
        NSLog("[JarBoxVM][Park] session=%llu jar=%@", gameSessionToken,
              URL(fileURLWithPath: jarPath).lastPathComponent)
        present(navigation, animated: false)
    }

    func resumeParkedGame() {
        if let library = sessionLibrary {
            guard libraryIsPresented, ownsLiveGameSession() else { return }
            library.resumeManagedGame(self)
            return
        }
        guard libraryIsPresented,
              let navigation = presentedViewController as? UINavigationController else { return }
        navigation.dismiss(animated: false) { [weak self] in
            guard let self else { return }
            self.libraryIsPresented = false
            guard self.ownsLiveGameSession() else { return }
            // Select the exact previously parked VM before waking its Treo
            // state. Never create/reload a Java heap just to show a tab.
            let visible = jvm_bridge_visible_session_token()
            guard visible == 0 || visible == self.gameSessionToken else { return }
            bindGameFrameView(self.emulatorView, token: self.gameSessionToken)
            guard jvm_bridge_focus_session(self.gameSessionToken) != 0 else {
                unbindGameFrameView(token: self.gameSessionToken)
                NSLog("[JarBoxVM][Focus] failed token=%llu", self.gameSessionToken)
                return
            }
            stopParkedTreo()
            if self.deferredGameAlert {
                self.deferredGameAlert = false
                self.showAlert()
            }
            NSLog("[JarBoxVM][Park] resumed session=%llu", self.gameSessionToken)
        }
    }

    private func restoreManagedGameFocus() {
        // Publish only a weak token route while no other tab owns focus.
        // Native owner checks still reject every frame until focus succeeds.
        let visible = jvm_bridge_visible_session_token()
        let eligible = ownsLiveGameSession() && (visible == 0 || visible == gameSessionToken)
        if eligible { bindGameFrameView(self.emulatorView, token: gameSessionToken) }
        guard eligible, jvm_bridge_focus_session(self.gameSessionToken) != 0 else {
            if eligible { unbindGameFrameView(token: gameSessionToken) }
            NSLog("[JarBoxVM][Focus] failed managed token=%llu", gameSessionToken)
            if !holdsNativeGameSession() {
                dismissEndedGame()
            } else {
                // A live but unfocusable parked session stays retained.
                dismiss(animated: false)
            }
            return
        }
        activeGameViewController = self
        libraryIsPresented = false
        stopParkedTreo()
        if deferredGameAlert {
            deferredGameAlert = false
            showAlert()
        }
    }

    func stopParkedGame() {
        guard ownsLiveGameSession() else { return }
        // Restore native wait/GC state before cooperative shutdown.
        stopParkedTreo()
        requestGameStop(reason: "library_stop")
    }

    @objc private func backTapped() {
        guard sessionLibrary?.tabMutationInProgress != true else { return }
        openLibraryKeepingGame()
    }

    // ============================================================
    // MARK: - View switching
    // ============================================================

    func showCanvasView() {
        formView.cancelAutomaticTextFocus()
        deferredGameAlert = false
        emulatorView.isHidden = false
        joystickView?.isHidden = layoutMode == .portrait
        numpadView?.isHidden = false
        formView.isHidden = true
        listView.isHidden = true
        if layoutMode == .ngage { numpadView?.updateCommands() }
        applyPadMode()
    }

    func showFormView(ownerKey: UInt64) {
        deferredGameAlert = false
        finishStartupWatchdog(readySurface: "form")
        formView.buildFromNativeData(ownerKey: ownerKey)
        formView.isHidden = false
        emulatorView.isHidden = true
        joystickView?.isHidden = true
        numpadView?.isHidden = true
        listView.isHidden = true
        cancelGameInput()
        applyPadMode()
        let token = gameSessionToken
        formView.scheduleAutomaticTextFocus { [weak self] in
            guard let self else { return false }
            return self.gameSessionToken == token && self.ownsVisibleGameSession() &&
                !self.gameStopRequested &&
                self.presentedViewController == nil
        }
    }

    func showListView(ownerKey: UInt64) {
        deferredGameAlert = false
        finishStartupWatchdog(readySurface: "list")
        listView.buildFromNativeData(ownerKey: ownerKey)
        listView.isHidden = false
        emulatorView.isHidden = true
        joystickView?.isHidden = true
        numpadView?.isHidden = true
        formView.isHidden = true
        cancelGameInput()
        applyPadMode()
    }

    func showAlert() {
        // Capture *both* the worker's immutable session token and the
        // MIDP render owner for every deferred Alert action and timeout.
        guard ownsLiveGameSession() else { return }
        finishStartupWatchdog(readySurface: "alert")
        let originToken = gameSessionToken
        if libraryIsPresented {
            // Keep the pending game Alert when Deep Treo revoked native
            // visibility; the token and owner are validated upon resume.
            deferredGameAlert = true
            return
        }
        guard ownsVisibleGameSession() else { return }
        formView.cancelAutomaticTextFocus()
        let originKey = j2me_ui_focused_owner_key()
        guard originKey != 0,
              j2me_render_visible_owner_key() == originKey else { return }
        let revision = j2me_ui_revision()
        // A revision alone is not enough: A and B may use the same value.
        // An Alert created by A must never post input to the focused B.
        let canDeliver: () -> Bool = { [weak self] in
            guard let self else { return false }
            return self.ownsJVMSession &&
                self.gameSessionToken == originToken &&
                jvm_bridge_visible_session_token() == originToken &&
                jvm_bridge_session_is_active_for_token(originToken) != 0 &&
                j2me_ui_focused_owner_key() == originKey &&
                j2me_render_visible_owner_key() == originKey &&
                j2me_ui_revision() == revision
        }
        let title = String(cString: j2me_ui_get_form_title())
        let text = String(cString: j2me_ui_get_alert_text())

        let alert = UIAlertController(title: title, message: text, preferredStyle: .alert)

        alertTimeoutWork?.cancel()
        alertTimeoutWork = nil

        let cmdCount = j2me_ui_get_command_count()
        if cmdCount == 0 {
            alert.addAction(UIAlertAction(title: "OK", style: .default) { [weak self] _ in
                guard canDeliver() else { return }
                self?.alertTimeoutWork?.cancel()
                j2me_input_post_touch_for_owner(originKey, Int32(J2ME_UI_ALERT_DISMISSED), revision, 0)
            })
        } else {
            for i in 0..<cmdCount {
                let label = String(cString: j2me_ui_get_command_label(Int32(i)))
                let cmdId = j2me_ui_get_command_id(Int32(i))
                alert.addAction(UIAlertAction(title: label, style: .default) { [weak self] _ in
                    guard canDeliver() else { return }
                    self?.alertTimeoutWork?.cancel()
                    j2me_input_post_touch_for_owner(originKey, Int32(J2ME_UI_COMMAND_ACTION), revision, cmdId)
                })
            }
        }

        present(alert, animated: true)

        let timeout = j2me_ui_get_alert_timeout()
        if timeout > 0 {
            let work = DispatchWorkItem { [weak alert] in
                guard canDeliver() else { return }
                alert?.dismiss(animated: true) {
                    guard canDeliver() else { return }
                    j2me_input_post_touch_for_owner(originKey, Int32(J2ME_UI_ALERT_DISMISSED), revision, 0)
                }
            }
            alertTimeoutWork = work
            DispatchQueue.main.asyncAfter(deadline: .now() + Double(timeout) / 1000.0, execute: work)
        }
    }
}

// MARK: - Game UI callback (global)

private(set) weak var activeGameViewController: GameViewController?

// UIKit rendering happens asynchronously. Validate the *same JVM generation*
// after the main-thread hop; a queued MIDP Alert from Tab A must never appear
// on Tab B even when their JAR path and screen revision happen to coincide.
private func dispatchMIDPScreenAction(_ action: Int32, _ revision: Int32,
                                      ownerKey: UInt64 = 0) {
    // The unowned legacy callback cannot prove whether A or B queued an
    // event. All iOS sessions install ownedGameUICallback; fail closed.
    guard ownerKey != 0 else { return }
    // Native focus replay can originate on UIKit rather than a Java
    // pthread. Do not infer its token from the previous foreground owner.
    // The immutable heap generation identifies this event; after the hop,
    // require the controller's own token to be the selected visible one.
    DispatchQueue.main.async {
        guard j2me_render_visible_owner_key() == ownerKey,
              j2me_ui_focused_owner_key() == ownerKey else { return }
        j2me_ui_lock_screen()
        defer { j2me_ui_unlock_screen() }
        guard revision == j2me_ui_revision(),
              j2me_render_visible_owner_key() == ownerKey,
              j2me_ui_focused_owner_key() == ownerKey,
              let vc = activeGameViewController,
              vc.ownsVisibleGameSession() else { return }
        switch action {
        case Int32(J2ME_UI_ACTION_SHOW_CANVAS):
            vc.showCanvasView()
        case Int32(J2ME_UI_ACTION_SHOW_FORM), Int32(J2ME_UI_ACTION_SHOW_TEXTBOX): vc.showFormView(ownerKey: ownerKey)
        case Int32(J2ME_UI_ACTION_SHOW_LIST):    vc.showListView(ownerKey: ownerKey)
        case Int32(J2ME_UI_ACTION_SHOW_ALERT):   vc.showAlert()
        default: break
        }
    }
}

let gameUICallback: @convention(c) (Int32, Int32) -> Void = { action, revision in
    dispatchMIDPScreenAction(action, revision)
}

let ownedGameUICallback: @convention(c) (Int32, Int32, UInt64) -> Void = {
    action, revision, ownerKey in
    guard ownerKey != 0 else { return }
    dispatchMIDPScreenAction(action, revision, ownerKey: ownerKey)
}
