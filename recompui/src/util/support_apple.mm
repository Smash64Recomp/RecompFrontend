#include "./file.h"
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <SDL.h>
#if IOS
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <SDL_syswm.h>
#endif

namespace recompui::file {
    void apple::dispatch_on_ui_thread(std::function<void()> func) {
        dispatch_async(dispatch_get_main_queue(), ^{
            func();
        });
    }

    std::optional<std::filesystem::path> apple::get_application_support_directory() {
#if IOS
        NSArray *dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
#else
        NSArray *dirs = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
#endif
        if ([dirs count] > 0) {
            NSString *dir = [dirs firstObject];
            return std::filesystem::path([dir UTF8String]);
        }
        return std::nullopt;
    }

    std::filesystem::path apple::get_bundle_resource_directory() {
        NSString *bundlePath = [[NSBundle mainBundle] resourcePath];
        return std::filesystem::path([bundlePath UTF8String]);
    }

    std::filesystem::path apple::get_bundle_directory() {
        NSString *bundlePath = [[NSBundle mainBundle] bundlePath];
        return std::filesystem::path([bundlePath UTF8String]);
    }
}

#if !IOS
// Used to swizzle the updateDrawableSize method in SDL_cocoametalview to not
// automatically resize the underlying CAMetalLayer when the window size changes.
static void MySwizzleSDLMetalView(void) {
    Class cls = objc_getClass("SDL_cocoametalview");
    if (!cls) {
        // Probably means SDL is using a different name, or the symbol is still hidden.
        return;
    }

    SEL originalSelector = sel_registerName("updateDrawableSize");
    SEL swizzledSelector = sel_registerName("my_updateDrawableSize");

    Method originalMethod = class_getInstanceMethod(cls, originalSelector);
    if (!originalMethod) {
        // The method might not exist or might get inlined in some SDL builds.
        return;
    }

    // Implementation of our replacement method
    IMP swizzledIMP = imp_implementationWithBlock(^void(id selfObj) {
        // (no-op)
    });

    // Swizzle method
    class_addMethod(cls, swizzledSelector, swizzledIMP, method_getTypeEncoding(originalMethod));
    Method swizzledMethod = class_getInstanceMethod(cls, swizzledSelector);
    method_exchangeImplementations(originalMethod, swizzledMethod);
}

__attribute__((constructor))
static void PatchSDLMetalViewConstructor() {
    // This runs as soon as the dynamic library/executable is loaded, before main().
    MySwizzleSDLMetalView();
}

#else

using DocumentCallback = std::function<void(bool, const std::list<std::filesystem::path>&)>;

@interface RecompDocumentPickerDelegate : NSObject <UIDocumentPickerDelegate>
{
@public
    DocumentCallback callback;
}
@end

@implementation RecompDocumentPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    std::list<std::filesystem::path> paths;
    for (NSURL *url in urls) {
        paths.emplace_back(url.fileSystemRepresentation);
    }
    auto completion = std::move(callback);
    callback = {};
    if (completion) {
        completion(!paths.empty(), paths);
    }
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    auto completion = std::move(callback);
    callback = {};
    if (completion) {
        completion(false, {});
    }
}
@end

void recompui::file::apple::open_document_picker(bool multiple, DocumentCallback callback) {
    dispatch_on_ui_thread([multiple, callback = std::move(callback)] {
        static RecompDocumentPickerDelegate *delegate = [RecompDocumentPickerDelegate new];
        if (delegate->callback) {
            callback(false, {});
            return;
        }

        SDL_Window *sdlWindow = SDL_GetWindowFromID(1);
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!sdlWindow || !SDL_GetWindowWMInfo(sdlWindow, &info)) {
            callback(false, {});
            return;
        }

        UIWindow *window = info.info.uikit.window;
        UIViewController *presenter = window.rootViewController;
        if (!presenter || presenter.presentedViewController) {
            callback(false, {});
            return;
        }

        UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc]
            initForOpeningContentTypes:@[UTTypeItem] asCopy:YES];
        picker.allowsMultipleSelection = multiple;
        picker.delegate = delegate;
        delegate->callback = callback;
        [presenter presentViewController:picker animated:YES completion:nil];
    });
}

#endif
