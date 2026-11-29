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

    static func install(delegate: UNUserNotificationCenterDelegate) {
        let center = UNUserNotificationCenter.current()
        center.delegate = delegate
        let details = UNNotificationAction(identifier: detailsAction, title: "Chi tiết", options: [.foreground])
        center.setNotificationCategories([UNNotificationCategory(identifier: category, actions: [details], intentIdentifiers: [])])
        center.requestAuthorization(options: [.alert]) { _, _ in }
        clear()
    }

    static func clear() {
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
        let summary = counts.tabs > 0 ? "Game đang chạy · \(counts.games) game · \(counts.tabs) tab" : "Không có game đang chạy"
        guard summary != lastSummary else { return }
        lastSummary = summary
        let center = UNUserNotificationCenter.current()
        center.removePendingNotificationRequests(withIdentifiers: [identifier])
        center.removeDeliveredNotifications(withIdentifiers: [identifier])
        let content = UNMutableNotificationContent()
        content.title = "JarBox"
        content.body = summary
        content.categoryIdentifier = category
        center.add(UNNotificationRequest(identifier: identifier, content: content, trigger: nil)) { error in
            if let error { NSLog("[JarBoxStatus] notification: %@", error.localizedDescription) }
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

