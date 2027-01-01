// Image-clock adaptation inspired by tr3tol/FlexClock (GPL-3.0 source).
// Artwork is separate from the source license; see fc_artwork_NOTICE.txt.
#import "ClockPresentation.h"
#import "ClockArtwork.h"
#import "LaraDigitArt.h"
#import "ClockLayout.h"
static uint64_t fc_key(RemoteCall*p){return remote_sel(p,"lara.flexclock.session.v1");}

static NSURL *fc_asset(unsigned index, BOOL animated, BOOL *custom) {
    *custom = NO;
    if (index < 10) {
        NSURL *url = LDACustomURL(index);
        *custom = url != nil;
        return url ?: LDADefaultURL(index, animated);
    }
    NSString *name = animated ? @"fc_anime_a_colon" : @"fc_anime_s_colon";
    for (NSString *dir in @[@"", @"Resources/FlexClock", @"FlexClock"]) {
        NSURL *url = [NSBundle.mainBundle URLForResource:name withExtension:@"gif" subdirectory:dir];
        if (url) return url;
    }
    return nil;
}

static uint64_t fc_prepared_png_image(IGDiagnosticBridge*b, NSData *png){
    if (!png.length) return 0;
    NSUInteger length=png.length;uint64_t bytes=RemoteArbCall(b.proc,malloc,length),data=0;if(!bytes)return 0;
    @try{if([b.proc remote_write:bytes from:png.bytes size:length])gr_call(b,remote_getClass(b.proc,"NSData"),"dataWithBytes:length:",@[GR_ARG(bytes),GR_ARG(length)],&data,8);}
    @finally{RemoteArbCall(b.proc,free,bytes);}
    return data?[b readOnMain:remote_getClass(b.proc,"UIImage") selector:"imageWithData:" argument:data]:0;
}
// Home Snow and Icon Shapes supply CGImages. The clock already has PNG data.
static uint64_t fc_png_image(IGDiagnosticBridge *b, CGImageRef image, NSArray<NSNumber *> *tint) {
    return fc_prepared_png_image(b, LaraClockPNG(image, tint));
}

static uint64_t fc_glyph(IGDiagnosticBridge *b, NSArray<NSData *> *pngs, double duration,
                         NSString **problem) {
    if (pngs.count == 1) {
        *problem = @"could not display the still image";
        return fc_prepared_png_image(b, pngs.firstObject);
    }
    uint64_t frames = gt_array(b), image = 0, result = 0;
    if (!frames) { *problem = @"could not allocate frames"; return 0; }
    NSData *previous = nil;
    for (NSUInteger i = 0; i < pngs.count; i++) {
        if (previous != pngs[i]) image = fc_prepared_png_image(b, pngs[i]);
        if (!image || b.failed) {
            *problem = [NSString stringWithFormat:@"could not display frame %lu of %lu",
                        (unsigned long)i + 1, (unsigned long)pngs.count];
            return 0;
        }
        [b send:frames selector:"addObject:" a:image b:0 c:0];
        previous = pngs[i];
    }
    *problem = @"could not assemble the animation";
    if ([b send:frames selector:"count" a:0 b:0 c:0] != pngs.count) return 0;
    if (!gr_call(b,remote_getClass(b.proc,"UIImage"),"animatedImageWithImages:duration:",
                 @[GR_ARG(frames),GR_ARG(duration)],&result,8)) return 0;
    return result;
}
static BOOL fc_stop(IGDiagnosticBridge*b,uint64_t app){
    uint64_t state=RemoteArbCall(b.proc,objc_getAssociatedObject,app,fc_key(b.proc));if(!state)return YES;
    uint64_t timer=ig_diag_value(b,state,"timer"),overlay=ig_diag_value(b,state,"overlay"),seen=ig_diag_value(b,state,"seen");if(timer)[b readOnMain:timer selector:"invalidate" argument:0];if(overlay)[b readOnMain:overlay selector:"removeFromSuperview" argument:0];
    uint64_t layers=[b readOnMain:seen selector:"allObjects" argument:0],n=[b send:layers selector:"count" a:0 b:0 c:0];if(n>4096)return NO;
    uint64_t key=ig_string(b.proc,"lara.flexclock.stockTime.v1");for(uint64_t i=0;i<n&&!b.failed;i++){uint64_t layer=[b send:layers selector:"objectAtIndex:" a:i b:0 c:0];[b readOnMain:layer selector:"removeAnimationForKey:" argument:key];}ig_release(b.proc,key);
    if(b.failed)return NO;RemoteArbCall(b.proc,objc_setAssociatedObject,app,fc_key(b.proc),0,OBJC_ASSOCIATION_RETAIN_NONATOMIC);return YES;
}
static uint64_t fc_target(IGDiagnosticBridge*b,uint64_t seq,uint64_t slot,const char*cls,const char*sel,NSArray*args){
    uint64_t nilObject=0,inv=gm_inv(b,0,cls,sel,args),target=gm_inv(b,inv,NULL,"setTarget:",@[GR_ARG(nilObject)]);
    return inv&&target&&gm_feed(b,seq,target,slot,2)&&gm_append(b,seq,target,0)?inv:0;
}
static BOOL fc_center_row(IGDiagnosticBridge*b,uint64_t overlay,uint64_t row,double width,double height,double offset){
    BOOL no=NO;if(!gr_call(b,row,"setTranslatesAutoresizingMaskIntoConstraints:",@[GR_ARG(no)],NULL,0))return NO;
    uint64_t constraints=gt_array(b);const char*anchors[]={"centerXAnchor","centerYAnchor","widthAnchor","heightAnchor"};
    for(unsigned i=0;i<4;i++){
        uint64_t a=[b readOnMain:row selector:anchors[i] argument:0],constraint=0;
        if(i<2){uint64_t other=[b readOnMain:overlay selector:anchors[i] argument:0];double value=i?offset:0;if(!gr_call(b,a,"constraintEqualToAnchor:constant:",@[GR_ARG(other),GR_ARG(value)],&constraint,8))return NO;}
        else{double value=i==2?width:height;if(!gr_call(b,a,"constraintEqualToConstant:",@[GR_ARG(value)],&constraint,8))return NO;}
        if(!constraint)return NO;[b send:constraints selector:"addObject:" a:constraint b:0 c:0];
    }
    return [b readOnMain:remote_getClass(b.proc,"NSLayoutConstraint") selector:"activateConstraints:" argument:constraints]&&!b.failed;
}
static BOOL fc_build(IGDiagnosticBridge*b,uint64_t seq,uint64_t app,uint64_t state,uint64_t digits,uint64_t periods,NSArray<NSNumber*>*views){
    RemoteCall*p=b.proc;uint64_t bytes=RemoteArbCall(p,malloc,256);if(!bytes)return NO;uint8_t zeros[256]={0};[p remote_write:bytes from:zeros size:256];NSUInteger length=256;BOOL freeWhenDone=YES;uint64_t data=0;
    if(!gr_call(b,remote_getClass(p,"NSData"),"dataWithBytesNoCopy:length:freeWhenDone:",@[GR_ARG(bytes),GR_ARG(length),GR_ARG(freeWhenDone)],&data,8)||!data){RemoteArbCall(p,free,bytes);return NO;}ig_put(p,state,"buffer",data);
    uint64_t transaction=remote_getClass(p,"CATransaction");BOOL yes=YES,no=NO;BOOL ok=gm_step(b,seq,transaction,"begin",@[],0)&&gm_step(b,seq,transaction,"setDisableActions:",@[GR_ARG(yes)],0);
    uint64_t formatter=gr_new(b,"NSDateFormatter","init",@[]),format=ig_string(p,LaraClockPattern(periods != 0, views.count >= 6)),localeId=ig_string(p,"en_US_POSIX"),locale=gr_new(b,"NSLocale","initWithLocaleIdentifier:",@[GR_ARG(localeId)]);ig_release(p,localeId);
    [b readOnMain:formatter selector:"setLocale:" argument:locale];[b readOnMain:formatter selector:"setDateFormat:" argument:format];ig_release(p,format);ig_put(p,state,"formatter",formatter);
    ok=ok&&gm_step(b,seq,remote_getClass(p,"NSDate"),"date",@[],bytes);
    uint64_t nilObject=0,string=gm_inv(b,formatter,NULL,"stringFromDate:",@[GR_ARG(nilObject)]);ok=ok&&gm_feed(b,seq,string,bytes,2)&&gm_append(b,seq,string,bytes+8);
    for(NSUInteger i=0;i<views.count&&ok;i++){
        BOOL suffix = periods && i + 1 == views.count;
        uint64_t images = suffix ? periods : digits;
        uint64_t view=views[i].unsignedLongLongValue,context=ig_msg(p,remote_getClass(p,"NSMutableDictionary"),"dictionary",0,0);NSRange range=NSMakeRange(i, suffix ? 2 : 1);NSUInteger zero=0;
        ok=gm_dynamic(b,seq,bytes+8,"NSString","substringWithRange:",@[GR_ARG(range)],bytes+16)&&gm_dynamic(b,seq,bytes+16,"NSString","integerValue",@[],bytes+24);
        uint64_t select=gm_inv(b,images,NULL,"objectAtIndex:",@[GR_ARG(zero)]);ok=ok&&gm_feed(b,seq,select,bytes+24,2)&&gm_append(b,seq,select,bytes+32)&&gt_store(b,seq,context,"candidate",bytes+32);
        ok=ok&&gm_step(b,seq,view,"image",@[],bytes+40)&&gt_store(b,seq,context,"current",bytes+40);
        uint64_t predicate=sl_predicate(b,"current != candidate",0),empty=gt_array(b),change=gt_array(b),choices=gt_array(b);
        ok=ok&&predicate&&sl_argument(b,change,view,"setImage:",bytes+32);
        [b send:choices selector:"addObject:" a:empty b:0 c:0];[b send:choices selector:"addObject:" a:change b:0 c:0];
        ok=ok&&gm_step(b,seq,predicate,"evaluateWithObject:",@[GR_ARG(context)],bytes+200)&&gt_choose(b,seq,bytes+200,choices,bytes+56);
    }
    // Search the currently instantiated CoverSheet tree every tick, including
    // after lock-screen recreation. The stock date is deliberately untouched.
    const char*windows[]={"SBCoverSheetWindow"},*hosts[]={"CSProminentDisplayView"};uint64_t rootPred=sl_classes(b,windows,1),hostPred=sl_classes(b,hosts,1),valid=sl_predicate(b,"timeView != nil",0),all=gt_array(b),flatten=ig_string(p,"@unionOfArrays.subviews");
    ok=ok&&gm_step(b,seq,all,"removeAllObjects",@[],0)&&gm_step(b,seq,app,"windows",@[],bytes)&&gm_dynamic(b,seq,bytes,"NSArray","filteredArrayUsingPredicate:",@[GR_ARG(rootPred)],bytes);
    for(unsigned depth=0;depth<16&&ok;depth++)ok=sl_argument(b,seq,all,"addObjectsFromArray:",bytes)&&gm_dynamic(b,seq,bytes,"NSArray","valueForKeyPath:",@[GR_ARG(flatten)],bytes);ig_release(p,flatten);
    ok=ok&&gm_step(b,seq,all,"filteredArrayUsingPredicate:",@[GR_ARG(hostPred)],bytes)&&gm_dynamic(b,seq,bytes,"NSArray","filteredArrayUsingPredicate:",@[GR_ARG(valid)],bytes)&&gm_dynamic(b,seq,bytes,"NSArray","count",@[],bytes+24);
    uint64_t countContext=ig_msg(p,remote_getClass(p,"NSMutableDictionary"),"dictionary",0,0),box=gm_inv(b,remote_getClass(p,"NSNumber"),NULL,"numberWithUnsignedInteger:",@[[NSData dataWithBytes:&(NSUInteger){0} length:sizeof(NSUInteger)]]);
    ok=ok&&gm_feed(b,seq,box,bytes+24,2)&&gm_append(b,seq,box,bytes+32)&&gt_store(b,seq,countContext,"hostMatches",bytes+32);
    uint64_t present=sl_predicate(b,"hostMatches > 0",0),show=gt_array(b),hide=gt_array(b),choices=gt_array(b),overlay=ig_diag_value(b,state,"overlay"),seen=ig_diag_value(b,state,"seen");
    ok=ok&&gm_step(b,hide,overlay,"setHidden:",@[GR_ARG(yes)],0);
    ok=ok&&gm_dynamic(b,show,bytes,"NSArray","firstObject",@[],bytes+16)&&gm_dynamic(b,show,bytes+16,"CSProminentDisplayView","timeView",@[],bytes+24)&&gm_dynamic(b,show,bytes+24,"UIView","layer",@[],bytes+32)&&sl_argument(b,show,seen,"addObject:",bytes+32);
    uint64_t hold=ig_diag_value(b,state,"hold"),holdKey=ig_string(p,"lara.flexclock.stockTime.v1");ok=ok&&gm_dynamic(b,show,bytes+32,"CALayer","addAnimation:forKey:",@[GR_ARG(hold),GR_ARG(holdKey)],0);ig_release(p,holdKey);
    CGRect rect=CGRectZero;uint64_t convert=fc_target(b,show,bytes+16,"CSProminentDisplayView","convertRect:fromView:",@[GR_ARG(rect),GR_ARG(nilObject)]),frame=gm_inv(b,overlay,NULL,"setFrame:",@[GR_ARG(rect)]);
    ok=ok&&gm_dynamic(b,show,bytes+24,"UIView","bounds",@[],bytes+40)&&gm_feed(b,show,convert,bytes+40,2)&&gm_feed(b,show,convert,bytes+24,3)&&gm_append(b,show,convert,bytes+40)&&gm_feed(b,show,frame,bytes+40,2)&&gm_append(b,show,frame,0);
    ok=ok&&gm_dynamic(b,show,bytes+16,"UIView","addSubview:",@[GR_ARG(overlay)],0)&&gm_step(b,show,overlay,"setHidden:",@[GR_ARG(no)],0)&&gm_step(b,show,overlay,"layoutIfNeeded",@[],0);
    [b send:choices selector:"addObject:" a:hide b:0 c:0];[b send:choices selector:"addObject:" a:show b:0 c:0];
    ok=ok&&gm_step(b,seq,present,"evaluateWithObject:",@[GR_ARG(countContext)],bytes+208)&&gt_choose(b,seq,bytes+208,choices,bytes+120);
    return ok&&gm_step(b,seq,transaction,"commit",@[],0)&&gm_step(b,seq,transaction,"flush",@[],0);
}
NSString *lara_flexclock(RemoteCall*proc,bool enabled,bool animated,double height,double offset,NSString*tintHex,bool seconds){
    if (!proc || proc.isBroken) return @"Anime Clock: display connection unavailable. No clock changes made.";
    BOOL twelveHour = enabled && [NSUserDefaults.standardUserDefaults boolForKey:@"animeClock12Hour"];
    NSMutableArray<NSArray<NSData *> *> *art = [NSMutableArray array];
    double aspect[11] = {0}, duration[11] = {0};
    LarpClockLayout layout = {0};
    NSData *am = nil, *pm = nil;
    // Disable must never depend on a valid tint, size, or digit pack. Prepare
    // replacement artwork before touching the currently displayed clock.
    if (enabled) {
        NSArray *palette = tintHex ? sb_parse_hex(tintHex) : nil;
        if (tintHex && !palette) return @"Anime Clock: invalid tint color.";
        if (!isfinite(height) || height < 40 || height > 200 ||
            !isfinite(offset) || offset < -100 || offset > 140) return @"Anime Clock: invalid size/offset.";
        for (unsigned i = 0; i < 11; ++i) @autoreleasepool {
            BOOL custom = NO;
            NSURL *url = fc_asset(i, animated, &custom);
            NSString *problem = nil;
            NSArray *frames = LaraClockFrames(url, animated, custom, palette, &aspect[i], &duration[i], &problem);
            if (!frames.count) {
                NSString *glyph = i == 10 ? @"colon" : [NSString stringWithFormat:@"digit %u", i];
                return [NSString stringWithFormat:@"Anime Clock: %@, %@.", glyph, problem ?: @"empty artwork"];
            }
            [art addObject:frames];
        }
        if (twelveHour) {
            am = LaraClockPeriodImage(NO);
            pm = LaraClockPeriodImage(YES);
            if (!am.length || !pm.length) return @"Anime Clock: could not prepare AM/PM.";
        }
        layout = LarpClockMakeLayout(height, UIScreen.mainScreen.bounds.size.width - 32,
                                     aspect[0], aspect[10], seconds, twelveHour);
        if (!layout.height) return @"Anime Clock: invalid layout.";
    }
    IGDiagnosticBridge*b=[IGDiagnosticBridge new];b.proc=proc;b.selectors=[NSMutableDictionary dictionary];uint64_t pool=ig_msg(proc,ig_msg(proc,remote_getClass(proc,"NSAutoreleasePool"),"alloc",0,0),"init",0,0);b.operations=ig_msg(proc,ig_msg(proc,remote_getClass(proc,"NSMutableArray"),"alloc",0,0),"init",0,0);BOOL installing=NO;
    @try{
        uint64_t app = [b readOnMain:remote_getClass(proc,"UIApplication") selector:"sharedApplication" argument:0];
        if (!app || b.failed) return @"Anime Clock: could not reach the lock screen.";
        if (!enabled) {
            if (!fc_stop(b, app) || b.failed || proc.isBroken) return @"Anime Clock: could not remove the current clock.";
            return @"Anime Clock removed; native time rendering restored. Date was unchanged.";
        }
        if(!remote_getClass(proc,"CSProminentDisplayView")||!remote_getClass(proc,"CSProminentTimeView"))return @"Anime Clock: native clock classes unavailable.";
        uint64_t digits = gt_array(b), colon = 0, periods = 0, morning = 0;
        if (!digits) return @"Anime Clock: could not allocate digits.";
        for (unsigned i = 0; i < 11; i++) {
            NSString *problem = nil;
            uint64_t image = fc_glyph(b, art[i], duration[i], &problem);
            if (!image || b.failed) {
                NSString *glyph = i == 10 ? @"colon" : [NSString stringWithFormat:@"digit %u", i];
                return [NSString stringWithFormat:@"Anime Clock: %@, %@.", glyph, problem ?: @"display unavailable"];
            }
            if (i < 10) [b send:digits selector:"addObject:" a:image b:0 c:0];
            else colon = image;
        }
        if ([b send:digits selector:"count" a:0 b:0 c:0] != 10) return @"Anime Clock: incomplete digit set.";
        if (twelveHour) {
            periods = gt_array(b);
            morning = fc_prepared_png_image(b, am);
            uint64_t evening = fc_prepared_png_image(b, pm);
            if (!periods || !morning || !evening || b.failed) return @"Anime Clock: could not load AM/PM.";
            for (unsigned hour = 0; hour < 24; ++hour) {
                [b send:periods selector:"addObject:" a:(hour < 12 ? morning : evening) b:0 c:0];
            }
            if ([b send:periods selector:"count" a:0 b:0 c:0] != 24) return @"Anime Clock: incomplete AM/PM set.";
        }
        uint64_t state=ig_msg(proc,remote_getClass(proc,"NSMutableDictionary"),"dictionary",0,0),overlay=gr_new(b,"UIView","init",@[]),row=gr_new(b,"UIView","init",@[]),seen=ig_msg(proc,remote_getClass(proc,"NSHashTable"),"weakObjectsHashTable",0,0);
        if(!state||!overlay||!row||!seen||b.failed)return @"Anime Clock: view allocation failed.";
        ig_put(proc,state,"overlay",overlay);ig_put(proc,state,"seen",seen);ig_put(proc,state,"digits",digits);ig_put(proc,state,"colon",colon);
        if (periods) ig_put(proc, state, "periods", periods);
        gr_values(b,overlay,@{@"hidden":@YES,@"userInteractionEnabled":@NO,@"clipsToBounds":@NO});gr_values(b,row,@{@"userInteractionEnabled":@NO});[b readOnMain:overlay selector:"addSubview:" argument:row];
        height=layout.height;
        NSMutableArray<NSNumber*>*views=[NSMutableArray array];double x=0,spacing=layout.spacing;
        for(unsigned i=0;i<layout.glyphCount;i++){
            BOOL isColon = i == 2 || (seconds && i == 5);
            BOOL suffix = twelveHour && i + 1 == layout.glyphCount;
            uint64_t first = suffix ? morning : isColon ? colon : [b send:digits selector:"objectAtIndex:" a:0 b:0 c:0];
            uint64_t view = gr_new(b,"UIImageView","initWithImage:",@[GR_ARG(first)]);
            double width = height * (suffix ? 0.45 : aspect[isColon ? 10 : 0]);
            CGRect frame = CGRectMake(x, 0, width, height);
            if(!view||!gr_call(b,view,"setFrame:",@[GR_ARG(frame)],NULL,0))return @"Anime Clock: glyph view failed.";
            gr_values(b,view,@{@"contentMode":@1,@"userInteractionEnabled":@NO});uint64_t layer=[b readOnMain:view selector:"layer" argument:0],nearest=ig_string(proc,"nearest");[b readOnMain:layer selector:"setMagnificationFilter:" argument:nearest];[b readOnMain:layer selector:"setMinificationFilter:" argument:nearest];ig_release(proc,nearest);
            [b readOnMain:row selector:"addSubview:" argument:view];if(!isColon)[views addObject:@(view)];x+=width+spacing;
        }
        if(!fc_center_row(b,overlay,row,x-spacing,height,offset))return @"Anime Clock: layout constraints failed.";
        uint64_t path=ig_string(proc,"opacity"),hold=ig_msg(proc,remote_getClass(proc,"CABasicAnimation"),"animationWithKeyPath:",path,0);ig_release(proc,path);
        uint64_t settings=ig_msg(proc,remote_getClass(proc,"NSMutableDictionary"),"dictionary",0,0),fill=ig_string(proc,"both");ig_put(proc,settings,"fromValue",ig_number(proc,0));ig_put(proc,settings,"toValue",ig_number(proc,0));ig_put(proc,settings,"duration",ig_number(proc,1));ig_put(proc,settings,"speed",ig_number(proc,0));ig_put(proc,settings,"timeOffset",ig_number(proc,0.5));ig_put(proc,settings,"removedOnCompletion",ig_number(proc,0));ig_put(proc,settings,"fillMode",fill);ig_release(proc,fill);
        [b readOnMain:hold selector:"setValuesForKeysWithDictionary:" argument:settings];ig_put(proc,state,"hold",hold);
        uint64_t seq=gt_array(b);ig_put(proc,state,"sequence",seq);if(!fc_build(b,seq,app,state,digits,periods,views)||b.failed)return [NSString stringWithFormat:@"Anime Clock: native update sequence failed (%@).",b.failureReason?:@"signature/layout"];
        // Only replace a working clock once the entire new row is ready.
        if (!fc_stop(b, app) || b.failed || proc.isBroken) return @"Anime Clock: could not remove the current clock.";
        RemoteArbCall(proc,objc_setAssociatedObject,app,fc_key(proc),state,OBJC_ASSOCIATION_RETAIN_NONATOMIC);installing=YES;
        uint64_t invoke=remote_sel(proc,"invoke"),driver=gm_inv(b,seq,NULL,"makeObjectsPerformSelector:",@[GR_ARG(invoke)]),nilObject=0,timer=0;double interval=0.5;BOOL repeats=YES;
        if(!driver||![b readOnMain:driver selector:"invoke" argument:0]||!gr_call(b,remote_getClass(proc,"NSTimer"),"scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:",@[GR_ARG(interval),GR_ARG(driver),GR_ARG(invoke),GR_ARG(nilObject),GR_ARG(repeats)],&timer,8)||!timer)return @"Anime Clock: timer setup failed.";
        ig_put(proc,state,"timer",timer);uint64_t loop=[b readOnMain:remote_getClass(proc,"NSRunLoop") selector:"mainRunLoop" argument:0],mode=ig_string(proc,NSRunLoopCommonModes.UTF8String);BOOL common=ig_main_two_objects(b,loop,"addTimer:forMode:",timer,mode);ig_release(proc,mode);if(!common||b.failed)return @"Anime Clock: run-loop setup failed.";
        installing=NO;return @"Anime clock applied.";
    }@finally{
        if(installing){b.failed=NO;uint64_t app=[b readOnMain:remote_getClass(proc,"UIApplication") selector:"sharedApplication" argument:0];fc_stop(b,app);}
        ig_msg(proc,pool,"drain",0,0);if(b.operations)[b send:b.operations selector:"performSelectorOnMainThread:withObject:waitUntilDone:" a:remote_sel(proc,"release") b:0 c:1];
    }
}

