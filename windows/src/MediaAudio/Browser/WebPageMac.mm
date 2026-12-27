// The Mac build only serves development. Here the browser is drawn with the web engine of the system, a few pictures a second, so that everything around it can be built and tested.
#include "WebPage.h"
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>
#include <QVideoFrame>
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>

namespace amvon { class MacPage; }

@interface AmvonWebRelay : NSObject <WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler>
@property (nonatomic) amvon::MacPage *page;
@end

namespace amvon {

class MacPage : public WebPage {
public:
    explicit MacPage(const Options &o) : options(o)
    {
        @autoreleasepool {
            relay = [AmvonWebRelay new];
            relay.page = this;
            WKWebViewConfiguration *c = [WKWebViewConfiguration new];
            c.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
            c.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
            [c.userContentController addUserScript:[[WKUserScript alloc] initWithSource:o.script.toNSString() injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:NO]];
            [c.userContentController addScriptMessageHandler:relay name:@"amvon"];
            view = [[WKWebView alloc] initWithFrame:NSMakeRect(0, 0, 960, 540) configuration:c];
            view.navigationDelegate = relay; view.UIDelegate = relay;
            if ([view respondsToSelector:NSSelectorFromString(@"_setWindowOcclusionDetectionEnabled:")]) [view setValue:@NO forKey:@"windowOcclusionDetectionEnabled"];
            for (NSString *k in @[@"URL", @"title", @"loading", @"estimatedProgress", @"canGoBack", @"canGoForward"]) [view addObserver:relay forKeyPath:k options:0 context:nullptr];
            // Far outside every screen, as in the Mac app: a page that lies in no window does not play.
            window = [[NSWindow alloc] initWithContentRect:NSMakeRect(-32000, -32000, 960, 540) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
            window.releasedWhenClosed = NO; window.hasShadow = NO; window.ignoresMouseEvents = YES; window.excludedFromWindowsMenu = YES; window.canHide = NO; window.backgroundColor = NSColor.blackColor;
            window.level = CGWindowLevelForKey(kCGMinimumWindowLevelKey); window.collectionBehavior = NSWindowCollectionBehaviorTransient | NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorCanJoinAllSpaces;
            [window.contentView addSubview:view];
        }
        clock.setInterval(80);
        connect(&clock, &QTimer::timeout, this, &MacPage::draw);
        setAwake(true);
    }
    ~MacPage() override
    {
        relay.page = nullptr;
        for (NSString *k in @[@"URL", @"title", @"loading", @"estimatedProgress", @"canGoBack", @"canGoForward"]) [view removeObserver:relay forKeyPath:k];
        [view.configuration.userContentController removeAllUserScripts];
        [view.configuration.userContentController removeScriptMessageHandlerForName:@"amvon"];
        [view stopLoading]; [view removeFromSuperview];
        [window orderOut:nil]; [window close];
    }
    void load(const QUrl &u) override
    {
        if (u.isLocalFile()) [view loadFileURL:u.toNSURL() allowingReadAccessToURL:[u.toNSURL() URLByDeletingLastPathComponent]];
        else [view loadRequest:[NSURLRequest requestWithURL:u.toNSURL()]];
    }
    void back() override { [view goBack]; }
    void forward() override { [view goForward]; }
    void reload() override { [view reload]; }
    void stop() override { [view stopLoading]; }
    void zoom(double f) override { view.pageZoom = f; }
    void resize(const QSize &p, double k) override
    {
        size = p; ratio = k;
        const NSSize s = NSMakeSize(p.width() / k, p.height() / k);
        [window setContentSize:s]; [window setFrameOrigin:NSMakePoint(-32000, -32000)];
        view.frame = NSMakeRect(0, 0, s.width, s.height);
    }
    void place(QWindow *, const QPoint &) override {}
    void setAwake(bool on) override { if (on) { [window orderFrontRegardless]; clock.start(); } else { [window orderOut:nil]; clock.stop(); } }
    void setMuted(bool on) override
    {
        const SEL s = NSSelectorFromString(@"_setPageMuted:");
        if ([view respondsToSelector:s]) reinterpret_cast<void (*)(id, SEL, NSUInteger)>([view methodForSelector:s])(view, s, on || options.isSilent ? 1 : 0);
    }
    void run(const QString &s) override { [view evaluateJavaScript:s.toNSString() completionHandler:nil]; }
    void forget(std::function<void()> done) override
    {
        const auto f = std::make_shared<std::function<void()>>(std::move(done));
        [view.configuration.websiteDataStore removeDataOfTypes:[WKWebsiteDataStore allWebsiteDataTypes] modifiedSince:NSDate.distantPast completionHandler:^{ (*f)(); }];
    }
    void mouse(QEvent::Type t, const QPointF &at, Qt::MouseButton b, Qt::MouseButtons, Qt::KeyboardModifiers) override
    {
        if (t == QEvent::MouseButtonPress) emit focused();
        if (t == QEvent::MouseButtonRelease && b == Qt::LeftButton) run(QStringLiteral("(e => e && e.click())(document.elementFromPoint(%1, %2)); 0").arg(at.x() / ratio).arg(at.y() / ratio));
    }
    void wheel(const QPointF &, const QPoint &d, Qt::MouseButtons, Qt::KeyboardModifiers) override { run(QStringLiteral("scrollBy(%1, %2); 0").arg(-d.x()).arg(-d.y())); }
    void leave() override {}
    void focus(bool) override {}
    void draw()
    {
        if (isDrawing) return;
        isDrawing = true;
        WKSnapshotConfiguration *c = [WKSnapshotConfiguration new];
        c.afterScreenUpdates = NO;
        const QPointer<MacPage> self(this);
        const QSize to = size;
        [view takeSnapshotWithConfiguration:c completionHandler:^(NSImage *i, NSError *) {
            if (!self) return;
            self->isDrawing = false;
            if (!i || to != self->size) return;
            QImage p(to, QImage::Format_RGBX8888);
            p.fill(Qt::black);
            CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CGContextRef x = CGBitmapContextCreate(p.bits(), size_t(to.width()), size_t(to.height()), 8, size_t(p.bytesPerLine()), space, kCGImageAlphaNoneSkipLast);
            CGColorSpaceRelease(space);
            CGContextDrawImage(x, CGRectMake(0, 0, to.width(), to.height()), [i CGImageForProposedRect:nil context:nil hints:nil]);
            CGContextRelease(x);
            emit self->drawn(QVideoFrame(p));
        }];
    }
    const Options options;
    WKWebView *view = nil;
private:
    AmvonWebRelay *relay = nil;
    NSWindow *window = nil;
    QTimer clock;
    QSize size{960, 540};
    double ratio = 1;
    bool isDrawing = false;
};
bool WebPage::isInstalled() { return true; }
std::unique_ptr<WebPage> WebPage::make(const Options &o) { return std::make_unique<MacPage>(o); }

} // namespace amvon

using amvon::MacPage;
using amvon::WebPage;

@implementation AmvonWebRelay
- (void)observeValueForKeyPath:(NSString *)k ofObject:(id)o change:(NSDictionary *)c context:(void *)x
{
    if (!_page) return;
    WKWebView *v = _page->view;
    if ([k isEqualToString:@"URL"]) { if (v.URL) emit _page->addressChanged(QUrl::fromNSURL(v.URL)); }
    else if ([k isEqualToString:@"title"]) emit _page->titleChanged(QString::fromNSString(v.title ?: @""));
    else if ([k isEqualToString:@"loading"]) emit _page->loadingChanged(v.loading);
    else if ([k isEqualToString:@"estimatedProgress"]) emit _page->progressChanged(v.estimatedProgress);
    else emit _page->historyChanged(v.canGoBack, v.canGoForward);
}
- (void)userContentController:(WKUserContentController *)c didReceiveScriptMessage:(WKScriptMessage *)m
{
    if (_page && [m.body isKindOfClass:NSDictionary.class]) emit _page->told(QJsonObject::fromVariantMap(QMap<QString, QVariant>(QJsonDocument::fromJson(QByteArray::fromNSData([NSJSONSerialization dataWithJSONObject:m.body options:0 error:nil])).object().toVariantMap())));
}
- (void)webView:(WKWebView *)w decidePolicyForNavigationAction:(WKNavigationAction *)a decisionHandler:(void (^)(WKNavigationActionPolicy))d
{
    const bool ok = _page && WebPage::mayOpen(QUrl::fromNSURL(a.request.URL), _page->options.allowsFiles);
    if (ok && a.shouldPerformDownload) { d(WKNavigationActionPolicyCancel); emit _page->fileOffered(); return; }
    d(ok ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView *)w decidePolicyForNavigationResponse:(WKNavigationResponse *)r decisionHandler:(void (^)(WKNavigationResponsePolicy))d
{
    if (r.canShowMIMEType) { d(WKNavigationResponsePolicyAllow); return; }
    d(WKNavigationResponsePolicyCancel);
    if (_page) emit _page->fileOffered();
}
- (void)webView:(WKWebView *)w didCommitNavigation:(WKNavigation *)n { if (_page) emit _page->begun(QUrl::fromNSURL(w.URL)); }
- (void)failed:(NSError *)e
{
    if (!_page || e.code == NSURLErrorCancelled || ([e.domain isEqualToString:@"WebKitErrorDomain"] && e.code == 102)) return;
    NSURL *u = e.userInfo[NSURLErrorFailingURLErrorKey];
    emit _page->failed(u ? QUrl::fromNSURL(u) : QUrl(), QString::fromNSString(e.localizedDescription));
}
- (void)webView:(WKWebView *)w didFailNavigation:(WKNavigation *)n withError:(NSError *)e { [self failed:e]; }
- (void)webView:(WKWebView *)w didFailProvisionalNavigation:(WKNavigation *)n withError:(NSError *)e { [self failed:e]; }
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)w { if (_page) emit _page->crashed(false); }
- (WKWebView *)webView:(WKWebView *)w createWebViewWithConfiguration:(WKWebViewConfiguration *)c forNavigationAction:(WKNavigationAction *)a windowFeatures:(WKWindowFeatures *)f
{
    if (a.request.URL) [w loadRequest:a.request];
    return nil;
}
- (void)ask:(WebPage::Question::Kind)k words:(NSString *)m preset:(NSString *)p frame:(WKFrameInfo *)f done:(void (^)(bool, NSString *))done
{
    if (!_page) { done(false, @""); return; }
    WebPage::Question q;
    q.kind = k; q.site = QString::fromNSString(f.request.URL.host ?: @""); q.words = QString::fromNSString(m ?: @""); q.preset = QString::fromNSString(p ?: @"");
    q.answer = [done](bool ok, const QString &typed) { done(ok, typed.toNSString()); };
    emit _page->asked(q);
}
- (void)webView:(WKWebView *)w runJavaScriptAlertPanelWithMessage:(NSString *)m initiatedByFrame:(WKFrameInfo *)f completionHandler:(void (^)(void))d { [self ask:WebPage::Question::Kind::Tell words:m preset:nil frame:f done:^(bool, NSString *) { d(); }]; }
- (void)webView:(WKWebView *)w runJavaScriptConfirmPanelWithMessage:(NSString *)m initiatedByFrame:(WKFrameInfo *)f completionHandler:(void (^)(BOOL))d { [self ask:WebPage::Question::Kind::Confirm words:m preset:nil frame:f done:^(bool ok, NSString *) { d(ok); }]; }
- (void)webView:(WKWebView *)w runJavaScriptTextInputPanelWithPrompt:(NSString *)m defaultText:(NSString *)t initiatedByFrame:(WKFrameInfo *)f completionHandler:(void (^)(NSString *))d { [self ask:WebPage::Question::Kind::Type words:m preset:t frame:f done:^(bool ok, NSString *s) { d(ok ? s : nil); }]; }
@end
