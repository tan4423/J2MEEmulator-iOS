//
//  AppDelegate.swift
//  J2MEEmulator
//
//  Created by Alexander Goremykin on 19.03.2026.
//

import UIKit
import UserNotifications

@MainActor enum JarBoxStatusNotification {
    static let identifier = "jarbox.running.status"
    static let category = "jarbox.running.category"
    static let detailsAction = "jarbox.running.details"
    static var pendingDetails = false
    private static var lastSummary: String?
    private static var generation: UInt64 = 0

    static func install(delegate: UNUserNotificationCenterDelegate) {
        let center = UNUserNotificationCenter.current()
        center.delegate = delegate
        let details = UNNotificationAction(identifier: detailsAction, title: "Chi tiết", options: [.foreground])
        center.setNotificationCategories([UNNotificationCategory(identifier: category, actions: [details], intentIdentifiers: [])])
        center.requestAuthorization(options: [.alert]) { granted, error in
            JarBoxFlightRecorder.shared.nativeSample("event=notification_authorization granted=\(granted ? 1 : 0) error=\(error == nil ? 0 : 1)")
        }
        clear()
    }

    static func clear() {
        generation &+= 1
        lastSummary = nil
        let center = UNUserNotificationCenter.current()
        center.removePendingNotificationRequests(withIdentifiers: [identifier])
        center.removeDeliveredNotifications(withIdentifiers: [identifier])
    }

    static func refreshIfBackground(library: AppsListViewController) {
        guard UIApplication.shared.applicationState == .background else { return }
        publish(library: library)
    }

    static func publish(library: AppsListViewController) {
        let counts = library.backgroundRunningSummary()
        guard counts.tabs > 0 else { clear(); return }
        let summary = "Game đang chạy · \(counts.games) game · \(counts.tabs) tab"
        guard summary != lastSummary else { return }
        generation &+= 1
        let requestGeneration = generation
        lastSummary = summary
        let center = UNUserNotificationCenter.current()
        // Settings are evidence only; don't delay scheduling for this callback.
        center.getNotificationSettings { settings in
            JarBoxFlightRecorder.shared.nativeSample("event=notification_settings authorization=\(settings.authorizationStatus.rawValue) alert=\(settings.alertSetting.rawValue) lock_screen=\(settings.lockScreenSetting.rawValue) notification_center=\(settings.notificationCenterSetting.rawValue)")
        }
        center.removePendingNotificationRequests(withIdentifiers: [identifier])
        center.removeDeliveredNotifications(withIdentifiers: [identifier])
        let content = UNMutableNotificationContent()
        content.title = "JarBox"
        content.body = summary
        content.categoryIdentifier = category
        content.sound = nil
        content.interruptionLevel = .passive
        // Quiet status snapshot: iOS adds it to the notification list without
        // interrupting the user. Lock Screen visibility follows user settings.
        // This is not a background execution grant.
        let trigger = UNTimeIntervalNotificationTrigger(timeInterval: 1, repeats: false)
        center.add(UNNotificationRequest(identifier: identifier, content: content, trigger: trigger)) { error in
            let failed = error != nil
            JarBoxFlightRecorder.shared.nativeSample("event=notification_scheduled ok=\(failed ? 0 : 1) mode=passive games=\(counts.games) tabs=\(counts.tabs)")
            if failed {
                Task { @MainActor in
                    guard generation == requestGeneration else { return }
                    lastSummary = nil
                }
            }
        }
    }
}

@main
class AppDelegate: UIResponder, UIApplicationDelegate, UNUserNotificationCenterDelegate {



    func application(_ application: UIApplication, didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?) -> Bool {
        JarBoxStatusNotification.install(delegate: self)
        return true
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
        willPresent notification: UNNotification,
        withCompletionHandler completionHandler: @escaping (UNNotificationPresentationOptions) -> Void) {
        let status = notification.request.identifier == "jarbox.running.status"
        Task { @MainActor in
            // JarBox status is never presented as a foreground banner.
            // Background delivery remains in Notification Center / Lock Screen.
            completionHandler(status ? [] : [.banner, .list])
        }
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
        didReceive response: UNNotificationResponse,
        withCompletionHandler completionHandler: @escaping () -> Void) {
        let identifier = response.notification.request.identifier
        let action = response.actionIdentifier
        Task { @MainActor in
            defer { completionHandler() }
            guard identifier == JarBoxStatusNotification.identifier,
                  action == JarBoxStatusNotification.detailsAction || action == UNNotificationDefaultActionIdentifier else { return }
            JarBoxStatusNotification.pendingDetails = true
            for case let scene as UIWindowScene in UIApplication.shared.connectedScenes {
                for window in scene.windows {
                    guard let nav = window.rootViewController as? UINavigationController,
                          let library = nav.viewControllers.first as? AppsListViewController else { continue }
                    library.showPendingStatusNotification()
                }
            }
        }
    }

    func applicationDidReceiveMemoryWarning(_ application: UIApplication) {
        // Record exactly one process-wide warning even if all games are hidden.
        jvm_bridge_memory_note_warning()
        JarBoxBackgroundDiagnostics.recordIncident("memory_warning")
        jvm_bridge_trim_classpath_cache()
        _ = j2me_render_trim_memory_cache()
        for scene in application.connectedScenes {
            guard let windowScene = scene as? UIWindowScene else { continue }
            for window in windowScene.windows {
                guard let nav = window.rootViewController as? UINavigationController,
                      let library = nav.viewControllers.first as? AppsListViewController else { continue }
                library.handleAppMemoryPressure()
            }
        }
    }

    // MARK: UISceneSession Lifecycle

    func application(_ application: UIApplication, configurationForConnecting connectingSceneSession: UISceneSession, options: UIScene.ConnectionOptions) -> UISceneConfiguration {
        // Called when a new scene session is being created.
        // Use this method to select a configuration to create the new scene with.
        return UISceneConfiguration(name: "Default Configuration", sessionRole: connectingSceneSession.role)
    }

    func application(_ application: UIApplication, didDiscardSceneSessions sceneSessions: Set<UISceneSession>) {
        // Called when the user discards a scene session.
        // If any sessions were discarded while the application was not running, this will be called shortly after application:didFinishLaunchingWithOptions.
        // Use this method to release any resources that were specific to the discarded scenes, as they will not return.
    }


}

