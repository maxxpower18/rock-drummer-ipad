#include "IosMidiDrag.h"

#if JUCE_IOS

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

@interface RDMidiDragView : UIView <UIDragInteractionDelegate>
@property (nonatomic, copy) NSString* (^createFilePathBlock)(void);
@property (nonatomic, copy) void (^onTapBlock)(void);
@property (nonatomic, strong) UIDragInteraction* dragInteraction;
@end

@implementation RDMidiDragView

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    if (self != nil)
    {
        self.backgroundColor = [UIColor clearColor];
        self.userInteractionEnabled = YES;
        self.multipleTouchEnabled = NO;

        self.dragInteraction = [[UIDragInteraction alloc] initWithDelegate:self];
        self.dragInteraction.enabled = YES;
        [self addInteraction:self.dragInteraction];

        UITapGestureRecognizer* tap = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(handleTap:)];
        [self addGestureRecognizer:tap];
    }
    return self;
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    [super touchesBegan:touches withEvent:event];
    self.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.14];
    self.layer.cornerRadius = 4.0;
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    [super touchesEnded:touches withEvent:event];
    self.backgroundColor = [UIColor clearColor];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    [super touchesCancelled:touches withEvent:event];
    self.backgroundColor = [UIColor clearColor];
}

- (void)handleTap:(UITapGestureRecognizer*)recognizer
{
    if (recognizer.state == UIGestureRecognizerStateEnded && self.onTapBlock != nil)
        self.onTapBlock();
}

- (NSArray<UIDragItem*>*)dragInteraction:(UIDragInteraction*)interaction
                itemsForBeginningSession:(id<UIDragSession>)session
{
    (void) interaction;
    (void) session;

    if (self.createFilePathBlock == nil)
        return @[];

    NSString* path = self.createFilePathBlock();
    if (path == nil || path.length == 0)
        return @[];

    NSURL* fileURL = [NSURL fileURLWithPath:path];
    if (fileURL == nil)
        return @[];

    NSString* midiTypeId = @"public.midi-audio";
    if (@available(iOS 14.0, *))
        midiTypeId = UTTypeMIDI.identifier;

    NSItemProvider* provider = [[NSItemProvider alloc] init];
    provider.suggestedName = [[fileURL lastPathComponent] stringByDeletingPathExtension];

    // Copy semantics (openInPlace = NO) so Logic Pro / REM.DAW can read the file outside our AUv3 sandbox.
    [provider registerFileRepresentationForTypeIdentifier:midiTypeId
                                              fileOptions:0
                                               visibility:NSItemProviderRepresentationVisibilityAll
                                              loadHandler:^NSProgress* (void (^completionHandler)(NSURL* _Nullable, BOOL, NSError* _Nullable))
    {
        completionHandler(fileURL, NO, nil);
        return nil;
    }];

    // Also register generic data representation for hosts that request raw MIDI bytes
    [provider registerDataRepresentationForTypeIdentifier:midiTypeId
                                               visibility:NSItemProviderRepresentationVisibilityAll
                                              loadHandler:^NSProgress* (void (^completionHandler)(NSData* _Nullable, NSError* _Nullable))
    {
        NSError* err = nil;
        NSData* data = [NSData dataWithContentsOfURL:fileURL options:0 error:&err];
        completionHandler(data, err);
        return nil;
    }];

    UIDragItem* item = [[UIDragItem alloc] initWithItemProvider:provider];
    item.localObject = [fileURL lastPathComponent];
    return @[ item ];
}

- (UITargetedDragPreview*)dragInteraction:(UIDragInteraction*)interaction
                    previewForLiftingItem:(UIDragItem*)item
                                  session:(id<UIDragSession>)session
{
    (void) interaction;
    (void) session;

    NSString* title = [item.localObject isKindOfClass:[NSString class]] ? (NSString*) item.localObject : @"Part.mid";

    UILabel* badge = [[UILabel alloc] init];
    badge.text = [NSString stringWithFormat:@"  MIDI: %@  ", title];
    badge.font = [UIFont boldSystemFontOfSize:14.0];
    badge.textColor = [UIColor blackColor];
    badge.backgroundColor = [UIColor colorWithRed:1.0 green:0.478 blue:0.184 alpha:0.95];
    badge.layer.cornerRadius = 8.0;
    badge.layer.masksToBounds = YES;
    [badge sizeToFit];
    CGRect f = badge.frame;
    f.size.height = MAX(f.size.height + 12.0, 34.0);
    badge.frame = f;

    UIDragPreviewParameters* params = [[UIDragPreviewParameters alloc] init];
    params.backgroundColor = [UIColor clearColor];

    CGPoint center = CGPointMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds));
    UIDragPreviewTarget* target = [[UIDragPreviewTarget alloc] initWithContainer:self center:center];
    return [[UITargetedDragPreview alloc] initWithView:badge parameters:params target:target];
}

- (BOOL)dragInteraction:(UIDragInteraction*)interaction sessionAllowsMoveOperation:(id<UIDragSession>)session
{
    (void) interaction;
    (void) session;
    return NO;
}

@end

struct IosMidiDragOverlay::Impl
{
    juce::Component::SafePointer<juce::Component> button;
    std::function<juce::File()> createFileFn;
    std::function<void()> onTapFn;
    RDMidiDragView* overlayView = nil;
    __weak UIView* hostView = nil;

    void detach()
    {
        if (overlayView != nil)
        {
            overlayView.createFilePathBlock = nil;
            overlayView.onTapBlock = nil;
            [overlayView removeFromSuperview];
            overlayView = nil;
        }
        hostView = nil;
    }

    ~Impl()
    {
        detach();
    }

    void ensureAttached()
    {
        if (button == nullptr)
            return;

        auto* top = button->getTopLevelComponent();
        if (top == nullptr)
            return;

        auto* peer = top->getPeer();
        if (peer == nullptr)
            return;

        UIView* nativeParent = (__bridge UIView*) peer->getNativeHandle();
        if (nativeParent == nil)
            return;

        if (overlayView != nil && hostView == nativeParent)
            return;

        detach();

        overlayView = [[RDMidiDragView alloc] initWithFrame:CGRectZero];
        hostView = nativeParent;

        auto createCopy = createFileFn;
        overlayView.createFilePathBlock = ^NSString*
        {
            if (! createCopy)
                return nil;
            const auto file = createCopy();
            if (! file.existsAsFile())
                return nil;
            return [NSString stringWithUTF8String:file.getFullPathName().toRawUTF8()];
        };

        auto tapCopy = onTapFn;
        overlayView.onTapBlock = ^
        {
            if (tapCopy)
                tapCopy();
        };

        [nativeParent addSubview:overlayView];
    }

    void update (bool visible)
    {
        ensureAttached();
        if (overlayView == nil || button == nullptr)
            return;

        if (! visible || ! button->isShowing())
        {
            overlayView.hidden = YES;
            return;
        }

        auto* top = button->getTopLevelComponent();
        if (top == nullptr)
        {
            overlayView.hidden = YES;
            return;
        }

        const auto area = top->getLocalArea (button.getComponent(), button->getLocalBounds())
                              .getIntersection (top->getLocalBounds());
        if (area.getWidth() < 20 || area.getHeight() < 12)
        {
            if (! overlayView.hidden)
                overlayView.hidden = YES;
            return;
        }

        const CGRect newFrame = CGRectMake ((CGFloat) area.getX(),
                                            (CGFloat) area.getY(),
                                            (CGFloat) area.getWidth(),
                                            (CGFloat) area.getHeight());
        if (! CGRectEqualToRect (overlayView.frame, newFrame))
            overlayView.frame = newFrame;

        if (overlayView.hidden)
        {
            overlayView.hidden = NO;
            [overlayView.superview bringSubviewToFront:overlayView];
        }
    }
};

IosMidiDragOverlay::IosMidiDragOverlay (juce::Component& targetButton,
                                        std::function<juce::File()> createMidiFileFn,
                                        std::function<void()> onTapFn)
    : impl (std::make_unique<Impl>())
{
    impl->button = &targetButton;
    impl->createFileFn = std::move (createMidiFileFn);
    impl->onTapFn = std::move (onTapFn);
}

IosMidiDragOverlay::~IosMidiDragOverlay() = default;

void IosMidiDragOverlay::updateBoundsAndVisibility (bool visible)
{
    if (impl != nullptr)
        impl->update (visible);
}

bool IosMidiDragOverlay::isAttached() const
{
    return impl != nullptr && impl->overlayView != nil;
}

#endif
