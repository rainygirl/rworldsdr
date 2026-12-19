// Native wrapper: shows index.html (bundled in Resources) in a titlebar-less WKWebView window.
// The page reports where the window may be dragged from (empty strip + radio panel, minus its controls).
import Cocoa
import WebKit
import MediaPlayer

let APPNAME = "R WorldSDR"
let TOPBAR: CGFloat = 32 // room for the traffic lights above the panel

// Runs in the page: reserve the top strip and report drag rects whenever the layout changes.
let PAGE_JS = """
(() => {
  const st = document.createElement('style');
  st.textContent = '.band{padding-top:\(Int(TOPBAR))px!important}';
  document.head.appendChild(st);
  const NO = 'button,input,a,[role=slider],#bars,.bandsel';
  const rect = el => { const r = el.getBoundingClientRect(); return [r.left, r.top, r.width, r.height]; };
  const send = () => {
    const v = document.querySelector('.vfd'); if (!v) return;
    window.webkit.messageHandlers.drag.postMessage({
      top: v.getBoundingClientRect().top,
      drag: [rect(v)],
      no: [...v.querySelectorAll(NO)].map(rect)
    });
  };
  new ResizeObserver(send).observe(document.body);
  addEventListener('load', send); setTimeout(send, 500);
  // play state for the media keys / Now Playing: #pp is labelled 'Stop' while a station plays
  const np = () => {
    const pp = document.getElementById('pp'), ps = document.getElementById('ps'); if (!pp) return;
    window.webkit.messageHandlers.np.postMessage({playing: pp.getAttribute('aria-label') === 'Stop', title: ps ? ps.textContent : ''});
  };
  new MutationObserver(np).observe(document.body, {subtree: true, childList: true, characterData: true, attributes: true, attributeFilter: ['aria-label']});
  np();
})();
"""

final class AppDelegate: NSObject, NSApplicationDelegate, WKScriptMessageHandler, WKNavigationDelegate {
  var window: NSWindow!
  var web: WKWebView!
  var topStrip: CGFloat = TOPBAR
  var dragRects: [NSRect] = [], noRects: [NSRect] = []

  func applicationDidFinishLaunching(_ n: Notification) {
    let cfg = WKWebViewConfiguration()
    cfg.mediaTypesRequiringUserActionForPlayback = []
    cfg.userContentController.addUserScript(WKUserScript(source: PAGE_JS, injectionTime: .atDocumentEnd, forMainFrameOnly: true))
    cfg.userContentController.add(self, name: "drag")
    cfg.userContentController.add(self, name: "np")
    web = WKWebView(frame: .zero, configuration: cfg)
    web.navigationDelegate = self
    let url = Bundle.main.url(forResource: "index", withExtension: "html")!
    web.loadFileURL(url, allowingReadAccessTo: url.deletingLastPathComponent())

    window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1200, height: 820),
                      styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
                      backing: .buffered, defer: false)
    window.title = APPNAME
    window.titleVisibility = .hidden
    window.titlebarAppearsTransparent = true
    window.isMovableByWindowBackground = false
    window.minSize = NSSize(width: 420, height: 500)
    window.backgroundColor = NSColor(red: 0.08, green: 0.08, blue: 0.09, alpha: 1)
    window.contentView = web
    window.setFrameAutosaveName("main")
    if !window.setFrameUsingName("main") { window.center() }
    window.makeKeyAndOrderFront(nil)

    // drag the window from the empty top strip and the radio panel (not its controls); double-click zooms
    NSEvent.addLocalMonitorForEvents(matching: .leftMouseDown) { [weak self] e in
      guard let self, e.window === self.window else { return e }
      let p = e.locationInWindow, y = self.web.bounds.height - p.y // to page coordinates (top-left origin)
      let pt = NSPoint(x: p.x, y: y)
      // leave the traffic lights alone
      let lights: [NSWindow.ButtonType] = [.closeButton, .miniaturizeButton, .zoomButton]
      if lights.contains(where: { t in self.window.standardWindowButton(t).map { b in b.convert(b.bounds, to: nil).insetBy(dx: -4, dy: -4).contains(p) } ?? false }) { return e }
      let inDrag = y < self.topStrip || self.dragRects.contains { $0.contains(pt) }
      guard inDrag, !self.noRects.contains(where: { $0.contains(pt) }) else { return e }
      if e.clickCount == 2 { self.window.performZoom(nil) } else { self.window.performDrag(with: e) }
      return nil
    }

    // standard menus so Cmd+Q / Cmd+W / Cmd+C / Cmd+V work
    let main = NSMenu(), appItem = NSMenuItem(), editItem = NSMenuItem(), winItem = NSMenuItem()
    [appItem, editItem, winItem].forEach(main.addItem)
    let appMenu = NSMenu()
    appMenu.addItem(withTitle: "Quit \(APPNAME)", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
    appItem.submenu = appMenu
    let edit = NSMenu(title: "Edit")
    for (t, s, k) in [("Cut", "cut:", "x"), ("Copy", "copy:", "c"), ("Paste", "paste:", "v"), ("Select All", "selectAll:", "a")] {
      edit.addItem(withTitle: t, action: Selector(s), keyEquivalent: k)
    }
    editItem.submenu = edit
    let win = NSMenu(title: "Window")
    win.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
    win.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
    winItem.submenu = win
    NSApp.mainMenu = main
    NSApp.activate(ignoringOtherApps: true)
    setupMediaKeys()
  }

  // play/pause media key (F8) and Control Center: press the page's play/stop button
  var playing = false, npTitle = ""
  func setupMediaKeys() {
    let rc = MPRemoteCommandCenter.shared()
    let press: (Bool?) -> MPRemoteCommandHandlerStatus = { [weak self] want in
      guard let self else { return .commandFailed }
      if want == nil || want! != self.playing { self.web.evaluateJavaScript("document.getElementById('pp').click()") }
      return .success
    }
    rc.togglePlayPauseCommand.addTarget { _ in press(nil) }
    rc.playCommand.addTarget { _ in press(true) }
    rc.pauseCommand.addTarget { _ in press(false) }
    rc.stopCommand.addTarget { _ in press(false) }
    updateNowPlaying()
  }
  func updateNowPlaying() {
    let c = MPNowPlayingInfoCenter.default()
    c.nowPlayingInfo = [MPMediaItemPropertyTitle: npTitle.isEmpty ? APPNAME : npTitle,
                        MPMediaItemPropertyArtist: APPNAME,
                        MPNowPlayingInfoPropertyIsLiveStream: true,
                        MPNowPlayingInfoPropertyPlaybackRate: playing ? 1.0 : 0.0]
    c.playbackState = playing ? .playing : .paused
  }

  func userContentController(_ c: WKUserContentController, didReceive m: WKScriptMessage) {
    guard let d = m.body as? [String: Any] else { return }
    if m.name == "np" {
      let p = (d["playing"] as? Bool) ?? false, t = (d["title"] as? String) ?? ""
      if p != playing || t != npTitle { playing = p; npTitle = t; updateNowPlaying() }
      return
    }
    let toRects = { (k: String) in ((d[k] as? [[Double]]) ?? []).map { NSRect(x: $0[0], y: $0[1], width: $0[2], height: $0[3]) } }
    topStrip = CGFloat((d["top"] as? Double) ?? Double(TOPBAR))
    dragRects = toRects("drag"); noRects = toRects("no")
  }

  // self-test hook: WEBSDR_SELFTEST=1 clicks the first station and prints the status line
  func webView(_ w: WKWebView, didFinish n: WKNavigation!) {
    // WEBSDR_EVAL=<js> runs that script once the page has loaded (screenshots, demos)
    if let js = ProcessInfo.processInfo.environment["WEBSDR_EVAL"] { w.evaluateJavaScript(js) }
    guard ProcessInfo.processInfo.environment["WEBSDR_SELFTEST"] != nil else { return }
    w.evaluateJavaScript("document.querySelector('#grid tr[data-r] td.nm').click()")
    DispatchQueue.main.asyncAfter(deadline: .now() + 12) {
      w.evaluateJavaScript("document.getElementById('status').textContent + ' | top ' + document.querySelector('.vfd').getBoundingClientRect().top") { r, e in
        print("SELFTEST", r ?? "", e ?? "", "drag", self.dragRects, "no", self.noRects.count); exit(0)
      }
    }
  }

  func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
